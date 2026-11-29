#include "nvos/cpu/round_robin.hpp"

#include <algorithm>

namespace nvos::cpu {

std::expected<void, SchedulerError> RoundRobinScheduler::add_process(core::Pid pid, [[maybe_unused]] core::PriorityLevel priority) {
  if (std::find(ready_queue_.begin(), ready_queue_.end(), pid) != ready_queue_.end()) {
    return std::unexpected(SchedulerError::duplicate(pid));
  }
  ready_queue_.push_back(pid);
  enrolled_.insert(pid);
  return {};
}

std::expected<std::optional<core::Pid>, SchedulerError> RoundRobinScheduler::schedule_next([[maybe_unused]] core::Tick current_tick) {
  if (ready_queue_.empty()) {
    running_ = std::nullopt;
    quantum_used_ = 0;
    return std::nullopt;
  }
  core::Pid next = ready_queue_.front();
  ready_queue_.pop_front();
  running_ = next;
  quantum_used_ = 0;
  return next;
}

std::expected<SchedulingAction, SchedulerError> RoundRobinScheduler::tick(std::optional<core::Pid> running_pid) {
  if (!running_pid.has_value()) {
    quantum_used_ = 0;
    return SchedulingAction::Continue;
  }

  ++quantum_used_;
  if (quantum_used_ >= quantum_) {
    quantum_used_ = 0;
    return SchedulingAction::Preempt;
  }
  return SchedulingAction::Continue;
}

std::expected<void, SchedulerError> RoundRobinScheduler::on_process_blocked(core::Pid pid) {
  if (running_ == pid) {
    running_ = std::nullopt;
    quantum_used_ = 0;
  }
  std::erase(ready_queue_, pid);
  return {};
}

std::expected<void, SchedulerError> RoundRobinScheduler::on_process_terminated(core::Pid pid) {
  if (running_ == pid) {
    running_ = std::nullopt;
    quantum_used_ = 0;
  }
  std::erase(ready_queue_, pid);
  enrolled_.erase(pid);
  return {};
}

}  // namespace nvos::cpu
