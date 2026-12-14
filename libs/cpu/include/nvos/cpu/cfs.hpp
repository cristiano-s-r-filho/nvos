#pragma once

#include <map>
#include <optional>
#include <vector>

#include "nvos/cpu/scheduler.hpp"

namespace nvos::cpu {

// CFS-Sim (Completely Fair Scheduler Simplificado) conforme especificação do trabalho:
// - vruntime inicial ao chegar = tempo_atual
// - w(prioridade) = 1.25^(prioridade - 1)  (para prioridade == 0, expoente = 0 -> w = 1.0)
// - vruntime += dt * w(prioridade)
// - próximo processo = menor vruntime; preempção quando outro processo pronto tem vruntime menor
class CfsScheduler final : public Scheduler {
 public:
  [[nodiscard]] std::string_view name() const noexcept override { return "CFS-Sim"; }

  [[nodiscard]] static double weight_for(core::PriorityLevel priority) noexcept;

  void on_tick_begin(core::Tick now) override { current_tick_ = now; }

  void notify_process_metadata(core::Pid pid,
                               [[maybe_unused]] std::uint64_t remaining_cpu_ticks,
                               [[maybe_unused]] std::optional<core::Tick> deadline,
                               core::PriorityLevel priority) override;

  void on_cpu_tick_consumed(core::Pid pid) override;

  std::expected<void, SchedulerError> add_process(core::Pid pid, core::PriorityLevel priority) override;
  std::expected<std::optional<core::Pid>, SchedulerError> schedule_next(core::Tick current_tick) override;
  std::expected<SchedulingAction, SchedulerError> tick(std::optional<core::Pid> running_pid) override;
  std::expected<void, SchedulerError> on_process_blocked(core::Pid pid) override;
  std::expected<void, SchedulerError> on_process_terminated(core::Pid pid) override;
  [[nodiscard]] bool has_ready_processes() const noexcept override { return !ready_queue_.empty(); }
  [[nodiscard]] bool should_preempt_on_arrival(core::Pid running_pid) const override;

  [[nodiscard]] double vruntime_of(core::Pid pid) const {
    auto it = process_info_.find(pid);
    return it != process_info_.end() ? it->second.vruntime : 0.0;
  }

 private:
  struct ProcessEntry {
    double weight{1.0};
    double vruntime{0.0};
  };

  core::Tick                       current_tick_{0};
  std::vector<core::Pid>           ready_queue_;
  std::map<core::Pid, ProcessEntry> process_info_;
  std::optional<core::Pid>         running_;
};

}  // namespace nvos::cpu
