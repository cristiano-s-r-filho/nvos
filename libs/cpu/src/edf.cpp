#include "nvos/cpu/edf.hpp"

#include <algorithm>

namespace nvos::cpu {

std::expected<void, SchedulerError> EdfScheduler::add_process(core::Pid pid, [[maybe_unused]] core::PriorityLevel priority) {
  auto it = std::find_if(ready_queue_.begin(), ready_queue_.end(),
                         [pid](const QueueItem& item) { return item.pid == pid; });
  if (it != ready_queue_.end()) {
    return std::unexpected(SchedulerError::duplicate(pid));
  }

  std::uint64_t dl = std::numeric_limits<std::uint64_t>::max();
  if (auto dit = deadlines_.find(pid); dit != deadlines_.end()) {
    dl = dit->second;
  }

  ready_queue_.push_back(QueueItem{pid, dl});
  return {};
}

std::expected<std::optional<core::Pid>, SchedulerError> EdfScheduler::schedule_next([[maybe_unused]] core::Tick current_tick) {
  if (ready_queue_.empty()) {
    running_ = std::nullopt;
    return std::nullopt;
  }

  auto best_it = std::min_element(ready_queue_.begin(), ready_queue_.end(),
                                  [](const QueueItem& a, const QueueItem& b) {
                                    if (a.deadline != b.deadline) return a.deadline < b.deadline;
                                    return a.pid < b.pid;
                                  });

  core::Pid next = best_it->pid;
  ready_queue_.erase(best_it);
  running_ = next;
  return next;
}

std::expected<SchedulingAction, SchedulerError> EdfScheduler::tick(std::optional<core::Pid> running_pid) {
  if (!running_pid.has_value() || ready_queue_.empty()) {
    return SchedulingAction::Continue;
  }

  std::uint64_t curr_dl = std::numeric_limits<std::uint64_t>::max();
  if (auto dit = deadlines_.find(*running_pid); dit != deadlines_.end()) {
    curr_dl = dit->second;
  }

  auto best_it = std::min_element(ready_queue_.begin(), ready_queue_.end(),
                                  [](const QueueItem& a, const QueueItem& b) {
                                    return a.deadline < b.deadline;
                                  });

  if (best_it != ready_queue_.end() && best_it->deadline < curr_dl) {
    return SchedulingAction::Preempt;
  }

  return SchedulingAction::Continue;
}

std::expected<void, SchedulerError> EdfScheduler::on_process_blocked(core::Pid pid) {
  if (running_ == pid) {
    running_ = std::nullopt;
  }
  std::erase_if(ready_queue_, [pid](const QueueItem& item) { return item.pid == pid; });
  return {};
}

std::expected<void, SchedulerError> EdfScheduler::on_process_terminated(core::Pid pid) {
  if (running_ == pid) {
    running_ = std::nullopt;
  }
  std::erase_if(ready_queue_, [pid](const QueueItem& item) { return item.pid == pid; });
  deadlines_.erase(pid);
  return {};
}

bool EdfScheduler::should_preempt_on_arrival(core::Pid running_pid) const {
  if (ready_queue_.empty()) return false;
  std::uint64_t curr_dl = std::numeric_limits<std::uint64_t>::max();
  if (auto dit = deadlines_.find(running_pid); dit != deadlines_.end()) {
    curr_dl = dit->second;
  }
  auto best_it = std::min_element(ready_queue_.begin(), ready_queue_.end(),
                                  [](const QueueItem& a, const QueueItem& b) {
                                    return a.deadline < b.deadline;
                                  });
  return best_it != ready_queue_.end() && best_it->deadline < curr_dl;
}

}  // namespace nvos::cpu
