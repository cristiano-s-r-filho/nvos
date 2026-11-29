#include "nvos/cpu/fcfs.hpp"

#include <algorithm>

namespace nvos::cpu {

std::expected<void, SchedulerError> FcfsScheduler::add_process(core::Pid pid, [[maybe_unused]] core::PriorityLevel priority) {
  // Se o processo já está na fila de prontos, reporta erro
  if (std::find(ready_queue_.begin(), ready_queue_.end(), pid) != ready_queue_.end()) {
    return std::unexpected(SchedulerError::duplicate(pid));
  }
  ready_queue_.push_back(pid);
  enrolled_.insert(pid);
  return {};
}

std::expected<std::optional<core::Pid>, SchedulerError> FcfsScheduler::schedule_next([[maybe_unused]] core::Tick current_tick) {
  if (ready_queue_.empty()) {
    running_ = std::nullopt;
    return std::nullopt;
  }
  core::Pid next = ready_queue_.front();
  ready_queue_.pop_front();
  running_ = next;
  return next;
}

std::expected<SchedulingAction, SchedulerError> FcfsScheduler::tick([[maybe_unused]] std::optional<core::Pid> running_pid) {
  // FCFS é estritamente não-preemptivo: corre até ceder ou terminar.
  return SchedulingAction::Continue;
}

std::expected<void, SchedulerError> FcfsScheduler::on_process_blocked(core::Pid pid) {
  if (running_ == pid) {
    running_ = std::nullopt;
  }
  std::erase(ready_queue_, pid);
  return {};
}

std::expected<void, SchedulerError> FcfsScheduler::on_process_terminated(core::Pid pid) {
  if (running_ == pid) {
    running_ = std::nullopt;
  }
  std::erase(ready_queue_, pid);
  enrolled_.erase(pid);
  return {};
}

}  // namespace nvos::cpu
