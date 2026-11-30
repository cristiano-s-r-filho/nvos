#include "nvos/cpu/priority.hpp"

#include <algorithm>

namespace nvos::cpu {

std::expected<void, SchedulerError> PriorityScheduler::add_process(core::Pid pid, core::PriorityLevel priority) {
  auto it = std::find_if(ready_queue_.begin(), ready_queue_.end(),
                         [pid](const QueueItem& item) { return item.pid == pid; });
  if (it != ready_queue_.end()) {
    return std::unexpected(SchedulerError::duplicate(pid));
  }

  priorities_[pid] = priority;
  ready_queue_.push_back(QueueItem{pid, priority});
  return {};
}

std::expected<std::optional<core::Pid>, SchedulerError> PriorityScheduler::schedule_next([[maybe_unused]] core::Tick current_tick) {
  if (ready_queue_.empty()) {
    running_ = std::nullopt;
    return std::nullopt;
  }

  // Menor valor numérico = maior prioridade; std::min_element preserva FIFO em empates.
  auto best_it = std::min_element(ready_queue_.begin(), ready_queue_.end(),
                                  [](const QueueItem& a, const QueueItem& b) {
                                    return a.priority < b.priority;
                                  });

  core::Pid next = best_it->pid;
  ready_queue_.erase(best_it);
  running_ = next;
  return next;
}

std::expected<SchedulingAction, SchedulerError> PriorityScheduler::tick(std::optional<core::Pid> running_pid) {
  if (!running_pid.has_value() || ready_queue_.empty()) {
    return SchedulingAction::Continue;
  }

  auto curr_it = priorities_.find(*running_pid);
  if (curr_it == priorities_.end()) {
    return SchedulingAction::Continue;
  }

  auto best_it = std::min_element(ready_queue_.begin(), ready_queue_.end(),
                                  [](const QueueItem& a, const QueueItem& b) {
                                    return a.priority < b.priority;
                                  });

  if (best_it != ready_queue_.end() && best_it->priority < curr_it->second) {
    return SchedulingAction::Preempt;
  }

  return SchedulingAction::Continue;
}

std::expected<void, SchedulerError> PriorityScheduler::on_process_blocked(core::Pid pid) {
  if (running_ == pid) {
    running_ = std::nullopt;
  }
  std::erase_if(ready_queue_, [pid](const QueueItem& item) { return item.pid == pid; });
  return {};
}

std::expected<void, SchedulerError> PriorityScheduler::on_process_terminated(core::Pid pid) {
  if (running_ == pid) {
    running_ = std::nullopt;
  }
  std::erase_if(ready_queue_, [pid](const QueueItem& item) { return item.pid == pid; });
  priorities_.erase(pid);
  return {};
}

bool PriorityScheduler::should_preempt_on_arrival(core::Pid running_pid) const {
  if (ready_queue_.empty()) return false;
  auto curr_it = priorities_.find(running_pid);
  if (curr_it == priorities_.end()) return false;
  auto best_it = std::min_element(ready_queue_.begin(), ready_queue_.end(),
                                  [](const QueueItem& a, const QueueItem& b) {
                                    return a.priority < b.priority;
                                  });
  return best_it != ready_queue_.end() && best_it->priority < curr_it->second;
}

}  // namespace nvos::cpu
