#pragma once

#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "nvos/core/arena.hpp"
#include "nvos/core/clock.hpp"
#include "nvos/core/error.hpp"
#include "nvos/core/ids.hpp"
#include "nvos/core/process.hpp"
#include "nvos/core/tick.hpp"
#include "nvos/cpu/scheduler.hpp"
#include "nvos/fs/fs.hpp"
#include "nvos/io/disk_controller.hpp"
#include "nvos/kernel/panic_boundary.hpp"
#include "nvos/kernel/snapshot.hpp"
#include "nvos/mem/manager.hpp"

namespace nvos::kernel {

struct KernelConfig {
  std::size_t   max_snapshots{10000};       // 0 = ilimitado
  std::uint32_t context_switch_overhead{0}; // sobrecarga_contexto (u.t.)
  std::uint32_t disk_cost{5};               // custo_disco (u.t.) em page fault
  std::uint64_t seed{42};                   // semente determinística para sorteio de páginas
};

class Kernel {
 public:
  using Config = KernelConfig;

  Kernel(std::unique_ptr<cpu::Scheduler> scheduler,
         std::unique_ptr<mem::MemoryManager> memory_mgr,
         std::unique_ptr<fs::FileSystem> filesystem = nullptr,
         std::unique_ptr<io::VirtualDiskController> disk_controller = nullptr,
         Config config = Config{});

  ~Kernel() = default;

  // Carrega processo na simulação
  core::Pid spawn_process(std::string name, core::Tick arrival,
                          core::PriorityLevel priority,
                          std::vector<core::InstructionToken> tape,
                          std::optional<core::Tick> deadline = std::nullopt,
                          std::uint32_t num_pages = 0);

  // Executa o Ciclo de Tick de Duas Fases (Two-Phase Commit Tick Cycle)
  // Devolve true se a simulação ainda tiver processos ativos, false se terminou.
  std::expected<bool, SimulatedKernelPanic> step_tick();

  // Executa até completion ou até max_ticks
  std::expected<void, SimulatedKernelPanic> run_until(core::Tick max_ticks);

  [[nodiscard]] core::Tick current_tick() const noexcept { return clock_.now(); }
  [[nodiscard]] bool is_running() const noexcept;
  [[nodiscard]] std::optional<core::Pid> running_pid() const noexcept { return running_pid_; }
  [[nodiscard]] const std::vector<TickSnapshot>& history() const noexcept { return history_; }
  [[nodiscard]] const TickSnapshot* latest_snapshot() const noexcept {
    return history_.empty() ? nullptr : &history_.back();
  }

  [[nodiscard]] const core::ProcessControlBlock* get_pcb(core::Pid pid) const;
  [[nodiscard]] const cpu::Scheduler& scheduler() const noexcept { return *scheduler_; }
  [[nodiscard]] const mem::MemoryManager& memory() const noexcept { return *memory_mgr_; }
  [[nodiscard]] const fs::FileSystem& filesystem() const noexcept { return *filesystem_; }
  [[nodiscard]] const io::VirtualDiskController& disk_controller() const noexcept { return *disk_controller_; }

  struct ProcessMetrics {
    core::Pid                 pid;
    std::string               name;
    std::uint64_t             arrival{0};
    std::uint64_t             execution_time{0};
    std::optional<std::uint64_t> deadline;
    std::uint8_t              priority{0};
    std::vector<std::uint64_t> start_ticks;
    std::optional<std::uint64_t> completion_tick;
    std::uint64_t             waiting_time{0};
    std::uint64_t             blocked_ticks{0};
    std::uint64_t             turnaround_time{0};
    bool                      deadline_ok{true};
  };

  struct SimulationMetrics {
    std::string   scheduler_name;
    std::string   page_replacement_policy;
    std::string   heap_allocator;
    std::uint64_t total_ticks{0};
    std::uint64_t cpu_busy_ticks{0};
    std::uint64_t cpu_idle_ticks{0};
    double        cpu_utilization{0.0};
    double        cpu_idle_ratio{0.0};
    std::size_t   processes_completed{0};
    double        throughput{0.0};
    double        avg_turnaround_time{0.0};
    double        avg_waiting_time{0.0};
    std::uint64_t context_switches{0};
    std::uint64_t preemptions{0};
    std::size_t   deadlines_missed{0};
    std::size_t   page_accesses{0};
    std::size_t   page_hits{0};
    double        page_hit_ratio{0.0};
    std::size_t   total_page_faults{0};
    std::size_t   tlb_hits{0};
    std::size_t   tlb_misses{0};
    double        tlb_hit_ratio{0.0};
    std::uint64_t disk_transfers{0};
    std::uint64_t sectors_read{0};
    std::uint64_t sectors_written{0};
    std::vector<ProcessMetrics> process_metrics;
  };

  [[nodiscard]] SimulationMetrics compute_metrics() const;

 private:
  struct PendingPageSwap {
    core::Pid     pid;
    mem::FrameId  frame;
    core::Tick    ready_at;
  };

  void phase1_collect_hardware_events();
  void phase2_arbitrate_and_mutate();

  Config                              config_;
  core::Clock                         clock_;
  core::Arena<core::ProcessControlBlock> pcb_arena_;
  std::map<core::Pid, core::Handle>   pid_to_handle_;

  std::unique_ptr<cpu::Scheduler>     scheduler_;
  std::unique_ptr<mem::MemoryManager> memory_mgr_;
  std::unique_ptr<fs::FileSystem>     filesystem_;
  std::unique_ptr<io::VirtualDiskController> disk_controller_;

  std::optional<core::Pid>            running_pid_;
  std::optional<core::Pid>            last_executed_pid_;
  std::optional<core::Pid>            pending_dispatch_pid_;
  std::uint32_t                       context_switch_remaining_{0};
  bool                                just_dispatched_{false};
  bool                                pending_slice_preempt_{false};
  bool                                tick_had_context_switch_{false};
  std::optional<core::Pid>            tick_executed_pid_;
  std::vector<core::Pid>              arrival_queue_;
  std::vector<core::Pid>              sleeping_queue_;
  std::vector<PendingPageSwap>        pending_swaps_;
  std::vector<core::Pid>              completed_io_wakeups_;

  std::vector<TickSnapshot>           history_;
  std::vector<std::string>            current_tick_events_;
  std::uint32_t                       next_pid_{1};
  std::uint64_t                       cpu_busy_ticks_{0};
  std::uint64_t                       context_switches_{0};
  std::uint64_t                       preemptions_{0};
};

}  // namespace nvos::kernel
