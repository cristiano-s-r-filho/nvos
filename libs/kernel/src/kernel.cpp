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
      disk_controller_(disk_controller ? std::move(disk_controller) : std::make_unique<io::VirtualDiskController>()) {
  if (scheduler_) {
    scheduler_->set_context_switch_overhead(config_.context_switch_overhead);
  }
}

core::Pid Kernel::spawn_process(std::string name, core::Tick arrival,
                                core::PriorityLevel priority,
                                std::vector<core::InstructionToken> tape,
                                std::optional<core::Tick> deadline,
                                std::uint32_t num_pages) {
  core::Pid pid{next_pid_++};
  core::ProcessControlBlock pcb = core::make_pcb(pid, std::move(name), arrival, priority, std::move(tape), deadline, num_pages);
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
  if (running_pid_.has_value()) return true;
  if (pending_dispatch_pid_.has_value()) return true;
  if (context_switch_remaining_ > 0) return true;
  if (!arrival_queue_.empty()) return true;
  if (!sleeping_queue_.empty()) return true;
  if (!pending_swaps_.empty()) return true;

  bool any_live = false;
  pcb_arena_.for_each([&](core::Handle, const core::ProcessControlBlock& pcb) {
    if (pcb.state.index() != static_cast<std::size_t>(core::StateKind::Terminated)) {
      any_live = true;
    }
  });
  return any_live;
}

// ---------- Utilitários de CPU ----------

// Calcula o total de ticks de CPU restantes na fita a partir de program_counter.
static std::uint64_t remaining_cpu_ticks(const core::ProcessControlBlock& pcb) {
  std::uint64_t total = 0;
  for (std::size_t i = pcb.program_counter; i < pcb.execution_tape.size(); ++i) {
    const auto& tok = pcb.execution_tape[i];
    if (auto* cpu_tok = std::get_if<core::Cpu>(&tok)) {
      total += cpu_tok->ticks;
    } else if (std::holds_alternative<core::MemoryRead>(tok) ||
               std::holds_alternative<core::MemoryWrite>(tok) ||
               std::holds_alternative<core::Alloc>(tok) ||
               std::holds_alternative<core::Free>(tok)) {
      total += 1;
    }
  }
  // Desconta progresso parcial no token Cpu atual
  if (pcb.program_counter < pcb.execution_tape.size()) {
    if (std::get_if<core::Cpu>(&pcb.execution_tape[pcb.program_counter])) {
      if (total >= pcb.current_token_progress) {
        total -= pcb.current_token_progress;
      }
    }
  }
  return total;
}

void Kernel::phase1_collect_hardware_events() {
  completed_io_wakeups_ = disk_controller_->poll_completions(clock_.now());
}

void Kernel::phase2_arbitrate_and_mutate() {
  core::Tick now = clock_.now();
  core::Tick end_of_tick{now.value + 1};
  tick_had_context_switch_ = false;
  tick_executed_pid_ = std::nullopt;
  bool tick_had_cpu_activity = false;

  auto count_blocked_this_tick = [&]() {
    pcb_arena_.for_each([&](core::Handle, core::ProcessControlBlock& pcb) {
      core::StateKind kind = core::kind_of(pcb.state);
      if (kind == core::StateKind::Blocked || kind == core::StateKind::Sleeping) {
        ++pcb.blocked_ticks;
      }
    });
  };

  auto check_and_finish_if_tape_done = [&](core::ProcessControlBlock& pcb, core::Pid pid) {
    if (pcb.program_counter < pcb.execution_tape.size()) {
      if (auto* ex = std::get_if<core::Exit>(&pcb.execution_tape[pcb.program_counter])) {
        (void)core::transition_to(pcb, core::Terminated{core::ExitNormal{ex->code}});
        pcb.completion_tick = end_of_tick;
        pcb.program_counter = pcb.execution_tape.size();
        (void)scheduler_->on_process_terminated(pid);
        current_tick_events_.push_back("PID " + std::to_string(pid.value) + " concluiu e executou Exit(" + std::to_string(ex->code) + ")");
        running_pid_ = std::nullopt;
        just_dispatched_ = false;
        pending_slice_preempt_ = false;
        return;
      }
    }
    if (pcb.program_counter >= pcb.execution_tape.size()) {
      (void)core::transition_to(pcb, core::Terminated{core::ExitNormal{0}});
      pcb.completion_tick = end_of_tick;
      (void)scheduler_->on_process_terminated(pid);
      current_tick_events_.push_back("Processo " + std::to_string(pid.value) + " terminou (fita concluída)");
      running_pid_ = std::nullopt;
      just_dispatched_ = false;
      pending_slice_preempt_ = false;
    }
  };

  // Notifica o escalonador do instante atual [now, now + 1)
  scheduler_->on_tick_begin(now);

  // 1. Processa Chegadas no instante `now`
  auto arr_it = arrival_queue_.begin();
  while (arr_it != arrival_queue_.end()) {
    core::Pid pid = *arr_it;
    auto* pcb = pcb_arena_.get(pid_to_handle_[pid]);
    if (pcb && pcb->arrival_tick <= now) {
      (void)core::transition_to(*pcb, core::Ready{});
      std::uint64_t rem = remaining_cpu_ticks(*pcb);
      scheduler_->notify_process_metadata(pid, rem, pcb->deadline, pcb->priority);
      (void)scheduler_->add_process(pid, pcb->priority);
      current_tick_events_.push_back("Processo " + std::to_string(pid.value) + " (" + pcb->name + ") chegou e entrou em Ready");
      arr_it = arrival_queue_.erase(arr_it);
    } else {
      ++arr_it;
    }
  }

  // 2. Acorda processos dormindo (wake_at <= now)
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

  // 3. Processa conclusões de I/O DMA e Page Swap (ready_at <= now)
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

  // 3b. Resolve expiração de quantum/fatia pendente da fronteira [now - 1, now)
  //     APÓS enfileirar novas chegadas e desbloqueios do instante `now`.
  //     Se a fila de prontos estiver vazia, evita falsa preempção e mantém execução contínua.
  if (pending_slice_preempt_) {
    pending_slice_preempt_ = false;
    if (running_pid_.has_value() && context_switch_remaining_ == 0 && scheduler_->has_ready_processes()) {
      core::Pid curr = *running_pid_;
      auto* pcb = pcb_arena_.get(pid_to_handle_[curr]);
      if (pcb) {
        (void)core::transition_to(*pcb, core::Ready{});
        (void)scheduler_->add_process(curr, pcb->priority);
        ++preemptions_;
        current_tick_events_.push_back("Preempção: PID " + std::to_string(curr.value) + " cedeu CPU e voltou para Ready");
      }
      running_pid_ = std::nullopt;
      just_dispatched_ = false;
    }
  }

  // 4. Preempção imediata por chegada/desbloqueio (Priority, EDF, SRTF, CFS, Autoral)
  if (running_pid_.has_value() && context_switch_remaining_ == 0) {
    core::Pid curr = *running_pid_;
    if (scheduler_->should_preempt_on_arrival(curr)) {
      auto* pcb = pcb_arena_.get(pid_to_handle_[curr]);
      if (pcb) {
        (void)core::transition_to(*pcb, core::Ready{});
        (void)scheduler_->add_process(curr, pcb->priority);
        ++preemptions_;
        current_tick_events_.push_back("Preempção por chegada: PID " + std::to_string(curr.value) + " retornou para Ready");
      }
      running_pid_ = std::nullopt;
      just_dispatched_ = false;
    }
  }

  // 5. Arbitragem e Despacho ANTES da execução do tick [now, now + 1)
  if (!running_pid_.has_value() && !pending_dispatch_pid_.has_value() && context_switch_remaining_ == 0) {
    auto next = scheduler_->schedule_next(now);
    if (next.has_value() && next->has_value()) {
      core::Pid next_pid = **next;
      auto* pcb = pcb_arena_.get(pid_to_handle_[next_pid]);
      if (pcb) {
        bool needs_switch = last_executed_pid_.has_value() && (*last_executed_pid_ != next_pid);
        if (needs_switch && config_.context_switch_overhead > 0) {
          pending_dispatch_pid_ = next_pid;
          context_switch_remaining_ = config_.context_switch_overhead;
          ++context_switches_;
          last_executed_pid_ = next_pid;
          current_tick_events_.push_back("Troca de contexto -> sobrecarga de " + std::to_string(config_.context_switch_overhead) + " u.t. para despachar PID " + std::to_string(next_pid.value));
        } else {
          (void)core::transition_to(*pcb, core::Running{});
          running_pid_ = next_pid;
          just_dispatched_ = true;
          if (needs_switch) ++context_switches_;
          last_executed_pid_ = next_pid;
          current_tick_events_.push_back("Escalonador despachou PID " + std::to_string(next_pid.value) + " (" + pcb->name + ") para CPU");
        }
      }
    }
  }

  // 6. Sobrecarga de troca de contexto (consome o tick [now, now + 1) como CPU ociosa)
  if (context_switch_remaining_ > 0) {
    --context_switch_remaining_;
    tick_had_context_switch_ = true;
    if (context_switch_remaining_ == 0 && pending_dispatch_pid_.has_value()) {
      core::Pid next_pid = *pending_dispatch_pid_;
      pending_dispatch_pid_ = std::nullopt;
      auto* pcb = pcb_arena_.get(pid_to_handle_[next_pid]);
      if (pcb) {
        (void)core::transition_to(*pcb, core::Running{});
        running_pid_ = next_pid;
        just_dispatched_ = true;
        current_tick_events_.push_back("Sobrecarga concluída -> PID " + std::to_string(next_pid.value) + " pronto para executar");
      }
    } else {
      current_tick_events_.push_back("Sobrecarga de troca de contexto (" + std::to_string(context_switch_remaining_) + " ticks restantes)");
    }
    count_blocked_this_tick();
    return;
  }

  // 7. Execução do Processo Running no intervalo [now, now + 1)
  if (running_pid_.has_value()) {
    core::Pid pid = *running_pid_;
    auto* pcb = pcb_arena_.get(pid_to_handle_[pid]);
    if (!pcb) {
      running_pid_ = std::nullopt;
      just_dispatched_ = false;
    } else if (pcb->program_counter >= pcb->execution_tape.size()) {
      (void)core::transition_to(*pcb, core::Terminated{core::ExitNormal{0}});
      pcb->completion_tick = now;
      (void)scheduler_->on_process_terminated(pid);
      current_tick_events_.push_back("Processo " + std::to_string(pid.value) + " terminou (fita vazia)");
      running_pid_ = std::nullopt;
      just_dispatched_ = false;
      pending_slice_preempt_ = false;
    } else {
      tick_had_cpu_activity = true;
      const auto& token = pcb->execution_tape[pcb->program_counter];
      auto record_cpu_start = [&]() {
        if (just_dispatched_) {
          pcb->start_ticks.push_back(now);
          just_dispatched_ = false;
        }
      };

      std::visit([&](const auto& t) {
        using T = std::decay_t<decltype(t)>;
        if constexpr (std::is_same_v<T, core::Cpu>) {
          record_cpu_start();
          ++pcb->current_token_progress;
          ++pcb->cpu_time_consumed;
          ++cpu_busy_ticks_;
          tick_executed_pid_ = pid;
          scheduler_->on_cpu_tick_consumed(pid);
          if (pcb->current_token_progress >= t.ticks) {
            pcb->current_token_progress = 0;
            ++pcb->program_counter;
            check_and_finish_if_tape_done(*pcb, pid);
          }
        } else if constexpr (std::is_same_v<T, core::Alloc>) {
          record_cpu_start();
          auto blk = memory_mgr_->allocate_heap(pid, t.bytes);
          if (blk.has_value()) {
            pcb->allocated_heap_blocks.push_back(blk->id);
            current_tick_events_.push_back("PID " + std::to_string(pid.value) + " alocou " + std::to_string(t.bytes) + " bytes no heap");
          } else {
            current_tick_events_.push_back("PID " + std::to_string(pid.value) + " falhou em alocar heap (OOM)");
          }
          ++pcb->program_counter;
          ++pcb->cpu_time_consumed;
          ++cpu_busy_ticks_;
          tick_executed_pid_ = pid;
          scheduler_->on_cpu_tick_consumed(pid);
          check_and_finish_if_tape_done(*pcb, pid);
        } else if constexpr (std::is_same_v<T, core::Free>) {
          record_cpu_start();
          (void)memory_mgr_->free_heap(pid, t.block_id);
          std::erase(pcb->allocated_heap_blocks, t.block_id);
          ++pcb->program_counter;
          ++pcb->cpu_time_consumed;
          ++cpu_busy_ticks_;
          tick_executed_pid_ = pid;
          scheduler_->on_cpu_tick_consumed(pid);
          check_and_finish_if_tape_done(*pcb, pid);
        } else if constexpr (std::is_same_v<T, core::MemoryRead> || std::is_same_v<T, core::MemoryWrite>) {
          std::uint32_t vaddr = t.virtual_addr;
          auto trans = memory_mgr_->translate(pid, mem::VirtualAddress{vaddr}, now);
          if (trans.has_value()) {
            record_cpu_start();
            ++pcb->program_counter;
            ++pcb->cpu_time_consumed;
            ++cpu_busy_ticks_;
            tick_executed_pid_ = pid;
            scheduler_->on_cpu_tick_consumed(pid);
            check_and_finish_if_tape_done(*pcb, pid);
          } else {
            (void)core::transition_to(*pcb, core::Blocked{core::BlockedOnPageFault{vaddr}});
            (void)scheduler_->on_process_blocked(pid);
            (void)memory_mgr_->handle_page_fault(trans.error(), now);
            pending_swaps_.push_back(PendingPageSwap{pid, mem::FrameId{0}, now + config_.disk_cost});
            current_tick_events_.push_back("Page Fault em 0x" + std::format("{:x}", vaddr) + " -> PID " + std::to_string(pid.value) + " bloqueado aguardando disco (" + std::to_string(config_.disk_cost) + " u.t.)");
            running_pid_ = std::nullopt;
            just_dispatched_ = false;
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
          just_dispatched_ = false;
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
          just_dispatched_ = false;
        } else if constexpr (std::is_same_v<T, core::Sleep>) {
          (void)core::transition_to(*pcb, core::Sleeping{now + t.ticks});
          (void)scheduler_->on_process_blocked(pid);
          sleeping_queue_.push_back(pid);
          ++pcb->program_counter;
          current_tick_events_.push_back("PID " + std::to_string(pid.value) + " adormeceu por " + std::to_string(t.ticks) + " ticks");
          running_pid_ = std::nullopt;
          just_dispatched_ = false;
        } else if constexpr (std::is_same_v<T, core::Exit>) {
          (void)core::transition_to(*pcb, core::Terminated{core::ExitNormal{t.code}});
          pcb->completion_tick = now;
          (void)scheduler_->on_process_terminated(pid);
          current_tick_events_.push_back("PID " + std::to_string(pid.value) + " executou Exit(" + std::to_string(t.code) + ")");
          running_pid_ = std::nullopt;
          just_dispatched_ = false;
        } else {
          record_cpu_start();
          ++pcb->program_counter;
          ++pcb->cpu_time_consumed;
          ++cpu_busy_ticks_;
          tick_executed_pid_ = pid;
          scheduler_->on_cpu_tick_consumed(pid);
          check_and_finish_if_tape_done(*pcb, pid);
        }
      }, token);
    }
  }

  // 8. Avaliação de Quantum / Preempção ao final do tick [now, now + 1)
  //    A reinserção efetiva na fila ocorre no início do tick `now + 1` (passo 3b),
  //    garantindo que chegadas/desbloqueios em `now + 1` entrem antes do processo preemptado
  //    e suprimindo preempções espúrias quando a fila de prontos está vazia.
  if (running_pid_.has_value()) {
    core::Pid pid = *running_pid_;
    auto* pcb = pcb_arena_.get(pid_to_handle_[pid]);
    if (pcb) {
      auto action = scheduler_->tick(pid);
      if (action.has_value() && (*action == cpu::SchedulingAction::Preempt || *action == cpu::SchedulingAction::Yield)) {
        pending_slice_preempt_ = true;
      }
    }
  } else {
    if (!tick_executed_pid_.has_value()) {
      scheduler_->on_idle_tick();
    }
    if (!tick_had_cpu_activity && !pending_dispatch_pid_.has_value()) {
      // CPU genuinamente ociosa (nenhum processo executou nem sofreu Page Fault/bloqueio neste tick)
      last_executed_pid_ = std::nullopt;
    }
  }

  // 9. Contabiliza blocked_ticks para processos em Blocked/Sleeping neste intervalo
  count_blocked_this_tick();
}

std::expected<bool, SimulatedKernelPanic> Kernel::step_tick() {
  current_tick_events_.clear();

  auto res = safe_subsystem_dispatch("KernelCore", [this]() {
    phase1_collect_hardware_events();
    phase2_arbitrate_and_mutate();
  });

  if (!res.has_value()) {
    return std::unexpected(res.error());
  }

  // Grava snapshot (usa tick_executed_pid_ para refletir quem efetivamente executou neste tick)
  TickSnapshot snap;
  snap.tick = clock_.now();
  snap.running_pid = tick_executed_pid_;
  snap.is_context_switch = tick_had_context_switch_;
  snap.events = current_tick_events_;

  pcb_arena_.for_each([&](core::Handle, const core::ProcessControlBlock& pcb) {
    core::StateKind kind = core::kind_of(pcb.state);
    bool dl_missed = false;
    if (kind == core::StateKind::Terminated && pcb.deadline.has_value() && pcb.completion_tick.has_value()) {
      dl_missed = pcb.completion_tick->value > pcb.deadline->value;
    }

    snap.process_states.push_back(ProcessSnapshot{
        pcb.pid, pcb.name, kind, pcb.program_counter, pcb.current_token_progress, pcb.cpu_time_consumed, dl_missed});

    switch (kind) {
      case core::StateKind::Ready:      snap.ready_pids.push_back(pcb.pid); break;
      case core::StateKind::Blocked:    snap.blocked_pids.push_back(pcb.pid); break;
      case core::StateKind::Sleeping:   snap.sleeping_pids.push_back(pcb.pid); break;
      case core::StateKind::Terminated: snap.terminated_pids.push_back(pcb.pid); break;
      default: break;
    }
    if (dl_missed) snap.deadline_missed_pids.push_back(pcb.pid);
  });

  if (config_.max_snapshots > 0 && history_.size() >= config_.max_snapshots) {
    history_.erase(history_.begin());
  }
  history_.push_back(std::move(snap));

  (void)clock_.advance_by(1);

  return is_running();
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
  m.cpu_idle_ticks = m.total_ticks > m.cpu_busy_ticks ? m.total_ticks - m.cpu_busy_ticks : 0;
  m.cpu_utilization = m.total_ticks > 0 ? static_cast<double>(m.cpu_busy_ticks) / static_cast<double>(m.total_ticks) : 0.0;
  m.cpu_idle_ratio = 1.0 - m.cpu_utilization;
  m.context_switches = context_switches_;
  m.preemptions = preemptions_;

  std::uint64_t total_turnaround = 0;
  std::uint64_t total_wait = 0;

  pcb_arena_.for_each([&](core::Handle, const core::ProcessControlBlock& pcb) {
    ProcessMetrics pm;
    pm.pid = pcb.pid;
    pm.name = pcb.name;
    pm.arrival = pcb.arrival_tick.value;
    pm.execution_time = pcb.cpu_time_consumed;
    pm.blocked_ticks = pcb.blocked_ticks;
    pm.priority = pcb.priority.value;
    for (const auto& st : pcb.start_ticks) {
      pm.start_ticks.push_back(st.value);
    }

    if (pcb.deadline.has_value()) {
      pm.deadline = pcb.deadline->value;
    }

    if (pcb.completion_tick.has_value()) {
      ++m.processes_completed;
      pm.completion_tick = pcb.completion_tick->value;
      std::uint64_t ta = pcb.completion_tick->value - pcb.arrival_tick.value;
      pm.turnaround_time = ta;
      total_turnaround += ta;

      // waiting_time = turnaround - cpu_time - blocked_ticks
      std::uint64_t non_wait = pcb.cpu_time_consumed + pcb.blocked_ticks;
      pm.waiting_time = ta >= non_wait ? ta - non_wait : 0;
      total_wait += pm.waiting_time;

      if (pcb.deadline.has_value()) {
        pm.deadline_ok = pcb.completion_tick->value <= pcb.deadline->value;
        if (!pm.deadline_ok) ++m.deadlines_missed;
      }
    }

    m.process_metrics.push_back(std::move(pm));
  });

  if (m.processes_completed > 0) {
    m.avg_turnaround_time = static_cast<double>(total_turnaround) / static_cast<double>(m.processes_completed);
    m.avg_waiting_time = static_cast<double>(total_wait) / static_cast<double>(m.processes_completed);
    m.throughput = static_cast<double>(m.processes_completed) / static_cast<double>(m.total_ticks);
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
