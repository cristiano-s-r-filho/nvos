#pragma once

#include <map>
#include <optional>
#include <vector>

#include "nvos/cpu/scheduler.hpp"

namespace nvos::cpu {

// Escalonador por Prioridades Tradicional (Preemptivo).
// Convenção: menor valor numérico = maior prioridade (ex: 1 > 2 > 3, ou 0 > 1).
class PriorityScheduler final : public Scheduler {
 public:
  [[nodiscard]] std::string_view name() const noexcept override { return "Priority"; }

  void notify_process_metadata(core::Pid pid,
                               [[maybe_unused]] std::uint64_t remaining_cpu_ticks,
                               [[maybe_unused]] std::optional<core::Tick> deadline,
                               core::PriorityLevel priority) override {
    priorities_[pid] = priority;
  }

  std::expected<void, SchedulerError> add_process(core::Pid pid, core::PriorityLevel priority) override;
  std::expected<std::optional<core::Pid>, SchedulerError> schedule_next(core::Tick current_tick) override;
  std::expected<SchedulingAction, SchedulerError> tick(std::optional<core::Pid> running_pid) override;
  std::expected<void, SchedulerError> on_process_blocked(core::Pid pid) override;
  std::expected<void, SchedulerError> on_process_terminated(core::Pid pid) override;
  [[nodiscard]] bool has_ready_processes() const noexcept override { return !ready_queue_.empty(); }
  [[nodiscard]] bool should_preempt_on_arrival(core::Pid running_pid) const override;

 private:
  struct QueueItem {
    core::Pid           pid;
    core::PriorityLevel priority;
  };

  std::vector<QueueItem>                   ready_queue_;
  std::map<core::Pid, core::PriorityLevel> priorities_;
  std::optional<core::Pid>                 running_;
};

}  // namespace nvos::cpu
