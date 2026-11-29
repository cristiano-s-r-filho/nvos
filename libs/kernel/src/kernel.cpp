#include "nvos/kernel/kernel.hpp"

#include <algorithm>
#include <format>

namespace nvos::kernel {

Kernel::Kernel(std::unique_ptr<cpu::Scheduler> scheduler,
               std::unique_ptr<mem::MemoryManager> memory_mgr,
               std::unique_ptr<fs::FileSystem> filesystem,
               std::unique_ptr<io::VirtualDiskController> disk_controller,
               Config config)
    : config_(config),
      scheduler_(std::move(scheduler)),
      memory_mgr_(std::move(memory_mgr)),
      filesystem_(filesystem ? std::move(filesystem) : std::make_unique<fs::MockInodeFileSystem>()),
      disk_controller_(disk_controller ? std::move(disk_controller) : std::make_unique<io::VirtualDiskController>()) {}

core::Pid Kernel::spawn_process(std::string name, core::Tick arrival,
                                core::PriorityLevel priority,
                                std::vector<core::InstructionToken> tape) {
  core::Pid pid{next_pid_++};
  core::ProcessControlBlock pcb = core::make_pcb(pid, std::move(name), arrival, priority, std::move(tape));
  core::Handle h = pcb_arena_.insert(std::move(pcb));
  pid_to_handle_[pid] = h;
  arrival_queue_.push_back(pid);
  return pid;
}

const core::ProcessControlBlock* Kernel::get_pcb(core::Pid pid) const {
  auto it = pid_to_handle_.find(pid);
  if (it == pid_to_handle_.end()) return nullptr;
  return pcb_arena_.get(it->second);
}

bool Kernel::is_running() const noexcept {
  // Simulação continua se houver chegadas futuras, processos em sleeping/blocked,
  // processos prontos no escalonador ou processo a correr.
  if (running_pid_.has_value()) return true;
  if (!arrival_queue_.empty()) return true;
  if (!sleeping_queue_.empty()) return true;
  if (!pending_swaps_.empty()) return true;

  // Verifica se há processos vivos que não estão Terminated
  bool any_live = false;
  pcb_arena_.for_each([&](core::Handle, const core::ProcessControlBlock& pcb) {
    if (pcb.state.index() != static_cast<std::size_t>(core::StateKind::Terminated)) {
      any_live = true;
    }
  });
  return any_live;
}

std::expected<bool, SimulatedKernelPanic> Kernel::step_tick() {
  current_tick_events_.clear();

  // Executa com barreira de isolamento (Panic Boundary)
  auto res = safe_subsystem_dispatch("KernelCore", [this]() {
    phase1_collect_hardware_events();
    phase2_arbitrate_and_mutate();
  });

  if (!res.has_value()) {
    return std::unexpected(res.error());
  }

  // Grava snapshot
  TickSnapshot snap;
  snap.tick = clock_.now();
  snap.running_pid = running_pid_;
  snap.events = current_tick_events_;

  pcb_arena_.for_each([&](core::Handle, const core::ProcessControlBlock& pcb) {
    core::StateKind kind = core::kind_of(pcb.state);
    snap.process_states.push_back(ProcessSnapshot{
        pcb.pid, pcb.name, kind, pcb.program_counter, pcb.current_token_progress, pcb.cpu_time_consumed});

    switch (kind) {
      case core::StateKind::Ready:      snap.ready_pids.push_back(pcb.pid); break;
      case core::StateKind::Blocked:    snap.blocked_pids.push_back(pcb.pid); break;
      case core::StateKind::Sleeping:   snap.sleeping_pids.push_back(pcb.pid); break;
      case core::StateKind::Terminated: snap.terminated_pids.push_back(pcb.pid); break;
      default: break;
    }
  });

  if (history_.size() >= config_.max_snapshots) {
    history_.erase(history_.begin());
  }
  history_.push_back(std::move(snap));

  // Avança o relógio por 1 tick virtual
  (void)clock_.advance_by(1);

  return is_running();
}

void Kernel::phase1_collect_hardware_events() {
  // Fase 1: Coleta PASSIVA de hardware (Read-Only).
  // NÃO invoca escalonador aqui! Apenas coleta eventos expirados.
  completed_io_wakeups_ = disk_controller_->poll_completions(clock_.now());
}

void Kernel::phase2_arbitrate_and_mutate() {
  core::Tick now = clock_.now();

  // 1. Processa Chegadas e Acordares de Sleeping
  auto arr_it = arrival_queue_.begin();
  while (arr_it != arrival_queue_.end()) {
    core::Pid pid = *arr_it;
    auto* pcb = pcb_arena_.get(pid_to_handle_[pid]);
    if (pcb && pcb->arrival_tick <= now) {
      (void)core::transition_to(*pcb, core::Ready{});
      (void)scheduler_->add_process(pid, pcb->priority);
      current_tick_events_.push_back("Processo " + std::to_string(pid.value) + " (" + pcb->name + ") chegou e entrou em Ready");
      arr_it = arrival_queue_.erase(arr_it);
    } else {
      ++arr_it;
    }
  }

  auto sleep_it = sleeping_queue_.begin();
  while (sleep_it != sleeping_queue_.end()) {
    core::Pid pid = *sleep_it;
    auto* pcb = pcb_arena_.get(pid_to_handle_[pid]);
    if (pcb) {
      if (auto* s = std::get_if<core::Sleeping>(&pcb->state); s && s->wake_at <= now) {
        (void)core::transition_to(*pcb, core::Ready{});
        (void)scheduler_->add_process(pid, pcb->priority);
        current_tick_events_.push_back("Processo " + std::to_string(pid.value) + " acordou do sono e entrou em Ready");
        sleep_it = sleeping_queue_.erase(sleep_it);
        continue;
      }
    }
    ++sleep_it;
  }

  // 2. Processa I/O e Swap completions
  for (core::Pid pid : completed_io_wakeups_) {
    auto* pcb = pcb_arena_.get(pid_to_handle_[pid]);
    if (pcb) {
      (void)core::transition_to(*pcb, core::Ready{});
      (void)scheduler_->add_process(pid, pcb->priority);
      current_tick_events_.push_back("Transferência de Disco DMA concluída para PID " + std::to_string(pid.value) + " -> Ready");
    }
  }
  completed_io_wakeups_.clear();

  auto swap_it = pending_swaps_.begin();
  while (swap_it != pending_swaps_.end()) {
    if (swap_it->ready_at <= now) {
      core::Pid pid = swap_it->pid;
      auto* pcb = pcb_arena_.get(pid_to_handle_[pid]);
      if (pcb) {
        (void)core::transition_to(*pcb, core::Ready{});
        (void)scheduler_->add_process(pid, pcb->priority);
        current_tick_events_.push_back("Swap de página concluído para PID " + std::to_string(pid.value) + " -> Ready");
      }
      swap_it = pending_swaps_.erase(swap_it);
    } else {
      ++swap_it;
    }
  }

  // 3. Execução do Processo Running & Avanço de Fita de Instruções
  if (running_pid_.has_value()) {
    core::Pid pid = *running_pid_;
    auto* pcb = pcb_arena_.get(pid_to_handle_[pid]);
    if (!pcb) {
      running_pid_ = std::nullopt;
    } else if (pcb->program_counter >= pcb->execution_tape.size()) {
      (void)core::transition_to(*pcb, core::Terminated{core::ExitNormal{0}});
      pcb->completion_tick = now;
      (void)scheduler_->on_process_terminated(pid);
      current_tick_events_.push_back("Processo " + std::to_string(pid.value) + " terminou (fita esgotada)");
      running_pid_ = std::nullopt;
    } else {
      const auto& token = pcb->execution_tape[pcb->program_counter];
      std::visit([&](const auto& t) {
        using T = std::decay_t<decltype(t)>;
        if constexpr (std::is_same_v<T, core::Cpu>) {
          ++pcb->current_token_progress;
          ++pcb->cpu_time_consumed;
          ++cpu_busy_ticks_;
          if (pcb->current_token_progress >= t.ticks) {
            pcb->current_token_progress = 0;
            ++pcb->program_counter;
            if (pcb->program_counter >= pcb->execution_tape.size()) {
              (void)core::transition_to(*pcb, core::Terminated{core::ExitNormal{0}});
              pcb->completion_tick = now;
              (void)scheduler_->on_process_terminated(pid);
              current_tick_events_.push_back("Processo " + std::to_string(pid.value) + " concluiu burst CPU e terminou");
              running_pid_ = std::nullopt;
            }
          }
        } else if constexpr (std::is_same_v<T, core::Alloc>) {
          auto blk = memory_mgr_->allocate_heap(pid, t.bytes);
          if (blk.has_value()) {
            pcb->allocated_heap_blocks.push_back(blk->id);
            current_tick_events_.push_back("PID " + std::to_string(pid.value) + " alocou " + std::to_string(t.bytes) + " bytes no heap");
          } else {
            current_tick_events_.push_back("PID " + std::to_string(pid.value) + " falhou em alocar heap (OOM)");
          }
          ++pcb->program_counter;
        } else if constexpr (std::is_same_v<T, core::Free>) {
          (void)memory_mgr_->free_heap(pid, t.block_id);
          std::erase(pcb->allocated_heap_blocks, t.block_id);
          ++pcb->program_counter;
        } else if constexpr (std::is_same_v<T, core::MemoryRead> || std::is_same_v<T, core::MemoryWrite>) {
          std::uint32_t vaddr = t.virtual_addr;
          auto trans = memory_mgr_->translate(pid, mem::VirtualAddress{vaddr}, now);
          if (trans.has_value()) {
            ++pcb->program_counter;
          } else {
            // Falta de página (Page Fault)
            (void)core::transition_to(*pcb, core::Blocked{core::BlockedOnPageFault{vaddr}});
            (void)scheduler_->on_process_blocked(pid);
            (void)memory_mgr_->handle_page_fault(trans.error(), now);
            // Simula latência de disco DMA (5 ticks virtuais)
            pending_swaps_.push_back(PendingPageSwap{pid, mem::FrameId{0}, now + 5});
            current_tick_events_.push_back("Page Fault em 0x" + std::format("{:x}", vaddr) + " -> PID " + std::to_string(pid.value) + " bloqueado aguardando disco");
            running_pid_ = std::nullopt;
          }
        } else if constexpr (std::is_same_v<T, core::FileRead>) {
          auto sectors_res = filesystem_->resolve_read_blocks(t.fd, 0, t.bytes);
          std::vector<std::uint32_t> sectors = sectors_res.value_or(std::vector<std::uint32_t>{10});
          (void)disk_controller_->schedule_transfer(pid, std::move(sectors), now, false);
          (void)core::transition_to(*pcb, core::Blocked{core::BlockedOnIo{1, 0}});
          (void)scheduler_->on_process_blocked(pid);
          current_tick_events_.push_back("PID " + std::to_string(pid.value) + " iniciou FileRead (" + std::to_string(t.bytes) + " bytes) -> Bloqueado em DMA de Disco");
          ++pcb->program_counter;
          running_pid_ = std::nullopt;
        } else if constexpr (std::is_same_v<T, core::FileWrite>) {
          std::vector<std::uint8_t> dummy(t.bytes, 0xFF);
          auto sectors_res = filesystem_->write_blocks(t.fd, 0, dummy);
          std::vector<std::uint32_t> sectors = sectors_res.value_or(std::vector<std::uint32_t>{10});
          (void)disk_controller_->schedule_transfer(pid, std::move(sectors), now, true);
          (void)core::transition_to(*pcb, core::Blocked{core::BlockedOnIo{1, 0}});
          (void)scheduler_->on_process_blocked(pid);
          current_tick_events_.push_back("PID " + std::to_string(pid.value) + " iniciou FileWrite (" + std::to_string(t.bytes) + " bytes) -> Bloqueado em DMA de Disco");
          ++pcb->program_counter;
          running_pid_ = std::nullopt;
        } else if constexpr (std::is_same_v<T, core::Sleep>) {
          (void)core::transition_to(*pcb, core::Sleeping{now + t.ticks});
          (void)scheduler_->on_process_blocked(pid);
          sleeping_queue_.push_back(pid);
          ++pcb->program_counter;
          current_tick_events_.push_back("PID " + std::to_string(pid.value) + " adormeceu por " + std::to_string(t.ticks) + " ticks");
          running_pid_ = std::nullopt;
        } else if constexpr (std::is_same_v<T, core::Exit>) {
          (void)core::transition_to(*pcb, core::Terminated{core::ExitNormal{t.code}});
          pcb->completion_tick = now;
          (void)scheduler_->on_process_terminated(pid);
          current_tick_events_.push_back("PID " + std::to_string(pid.value) + " executou Exit(" + std::to_string(t.code) + ")");
          running_pid_ = std::nullopt;
        } else {
          ++pcb->program_counter;
        }
      }, token);
    }
  }

  // 4. Tick do Escalonador (Avaliação de Preempção / Quantum)
  if (running_pid_.has_value()) {
    core::Pid pid = *running_pid_;
    auto* pcb = pcb_arena_.get(pid_to_handle_[pid]);
    if (pcb) {
      auto action = scheduler_->tick(pid);
      if (action.has_value() && (*action == cpu::SchedulingAction::Preempt || *action == cpu::SchedulingAction::Yield)) {
        (void)core::transition_to(*pcb, core::Ready{});
        (void)scheduler_->add_process(pid, pcb->priority);
        current_tick_events_.push_back("Preempção: PID " + std::to_string(pid.value) + " cedeu CPU e voltou para Ready");
        running_pid_ = std::nullopt;
      }
    }
  }

  // 5. Arbitragem e Despacho Unificado do Escalonador (Autoridade Única)
  if (!running_pid_.has_value()) {
    auto next = scheduler_->schedule_next(now);
    if (next.has_value() && next->has_value()) {
      core::Pid next_pid = **next;
      auto* pcb = pcb_arena_.get(pid_to_handle_[next_pid]);
      if (pcb) {
        (void)core::transition_to(*pcb, core::Running{});
        running_pid_ = next_pid;
        current_tick_events_.push_back("Escalonador despachou PID " + std::to_string(next_pid.value) + " (" + pcb->name + ") para CPU");
      }
    }
  }
}

std::expected<void, SimulatedKernelPanic> Kernel::run_until(core::Tick max_ticks) {
  while (clock_.now() < max_ticks && is_running()) {
    auto ok = step_tick();
    if (!ok.has_value()) {
      return std::unexpected(ok.error());
    }
    if (!*ok) break;
  }
  return {};
}

Kernel::SimulationMetrics Kernel::compute_metrics() const {
  SimulationMetrics m;
  m.scheduler_name = std::string(scheduler_->name());
  m.page_replacement_policy = std::string(memory_mgr_->page_replacement_policy_name());
  m.heap_allocator = std::string(memory_mgr_->heap_allocator_name());
  m.total_ticks = clock_.now().value;
  m.cpu_busy_ticks = cpu_busy_ticks_;
  m.cpu_utilization = m.total_ticks > 0 ? static_cast<double>(m.cpu_busy_ticks) / static_cast<double>(m.total_ticks) : 0.0;

  std::uint64_t total_turnaround = 0;
  std::uint64_t total_wait = 0;

  pcb_arena_.for_each([&](core::Handle, const core::ProcessControlBlock& pcb) {
    if (pcb.completion_tick.has_value()) {
      ++m.processes_completed;
      std::uint64_t ta = pcb.completion_tick->value - pcb.arrival_tick.value;
      total_turnaround += ta;
      if (ta >= pcb.cpu_time_consumed) {
        total_wait += (ta - pcb.cpu_time_consumed);
      }
    }
  });

  if (m.processes_completed > 0) {
    m.avg_turnaround_time = static_cast<double>(total_turnaround) / static_cast<double>(m.processes_completed);
    m.avg_waiting_time = static_cast<double>(total_wait) / static_cast<double>(m.processes_completed);
  }

  m.page_accesses = memory_mgr_->page_accesses();
  m.page_hits = memory_mgr_->page_hits();
  m.page_hit_ratio = memory_mgr_->page_hit_ratio();
  m.total_page_faults = memory_mgr_->page_faults();
  m.tlb_hits = memory_mgr_->tlb_hits();
  m.tlb_misses = memory_mgr_->tlb_misses();
  m.tlb_hit_ratio = memory_mgr_->tlb_hit_ratio();

  m.disk_transfers = disk_controller_->total_transfers();
  m.sectors_read = disk_controller_->total_sectors_read();
  m.sectors_written = disk_controller_->total_sectors_written();

  return m;
}

}  // namespace nvos::kernel
