#pragma once

#include <deque>
#include <optional>
#include <set>

#include "nvos/cpu/scheduler.hpp"

namespace nvos::cpu {

class FcfsScheduler final : public Scheduler {
 public:
  [[nodiscard]] std::string_view name() const noexcept override { return "FCFS"; }

  std::expected<void, SchedulerError> add_process(core::Pid pid, core::PriorityLevel priority) override;
  std::expected<std::optional<core::Pid>, SchedulerError> schedule_next(core::Tick current_tick) override;
  std::expected<SchedulingAction, SchedulerError> tick(std::optional<core::Pid> running_pid) override;
  std::expected<void, SchedulerError> on_process_blocked(core::Pid pid) override;
  std::expected<void, SchedulerError> on_process_terminated(core::Pid pid) override;
  [[nodiscard]] bool has_ready_processes() const noexcept override { return !ready_queue_.empty(); }

  [[nodiscard]] std::size_t ready_count() const noexcept { return ready_queue_.size(); }

 private:
  std::deque<core::Pid> ready_queue_;
  std::set<core::Pid>   enrolled_;
  std::optional<core::Pid> running_;
};

}  // namespace nvos::cpu
