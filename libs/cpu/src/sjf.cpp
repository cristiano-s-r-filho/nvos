#include "nvos/cpu/sjf.hpp"

#include <algorithm>

namespace nvos::cpu {

std::expected<void, SchedulerError> SjfScheduler::add_process(core::Pid pid, [[maybe_unused]] core::PriorityLevel priority) {
  auto it = std::find_if(ready_queue_.begin(), ready_queue_.end(), [pid](const QueueItem& item) {
    return item.pid == pid;
  });
  if (it != ready_queue_.end()) {
    return std::unexpected(SchedulerError::duplicate(pid));
  }

  std::uint64_t burst = 10;  // estimativa padrão se não fornecida
  if (auto bit = burst_estimates_.find(pid); bit != burst_estimates_.end()) {
    burst = bit->second;
  }

  ready_queue_.push_back(QueueItem{pid, burst, core::Tick{0}});
  return {};
}

std::expected<std::optional<core::Pid>, SchedulerError> SjfScheduler::schedule_next([[maybe_unused]] core::Tick current_tick) {
  if (ready_queue_.empty()) {
    running_ = std::nullopt;
    return std::nullopt;
  }

  // Ordena por menor burst restante
  auto best_it = std::min_element(ready_queue_.begin(), ready_queue_.end(), [](const QueueItem& a, const QueueItem& b) {
    if (a.burst != b.burst) return a.burst < b.burst;
    return a.pid < b.pid;
  });

  core::Pid next = best_it->pid;
  ready_queue_.erase(best_it);
  running_ = next;
  return next;
}

std::expected<SchedulingAction, SchedulerError> SjfScheduler::tick(std::optional<core::Pid> running_pid) {
  if (!preemptive_ || !running_pid.has_value() || ready_queue_.empty()) {
    return SchedulingAction::Continue;
  }

  // Se SRTF preemptivo, verifica se há algum processo na fila com burst restante menor que o atual
  std::uint64_t curr_burst = 10;
  if (auto it = burst_estimates_.find(*running_pid); it != burst_estimates_.end()) {
    curr_burst = it->second;
  }

  auto best_it = std::min_element(ready_queue_.begin(), ready_queue_.end(), [](const QueueItem& a, const QueueItem& b) {
    return a.burst < b.burst;
  });

  if (best_it != ready_queue_.end() && best_it->burst < curr_burst) {
    return SchedulingAction::Preempt;
  }

  return SchedulingAction::Continue;
}

std::expected<void, SchedulerError> SjfScheduler::on_process_blocked(core::Pid pid) {
  if (running_ == pid) {
    running_ = std::nullopt;
  }
  std::erase_if(ready_queue_, [pid](const QueueItem& item) { return item.pid == pid; });
  return {};
}

std::expected<void, SchedulerError> SjfScheduler::on_process_terminated(core::Pid pid) {
  if (running_ == pid) {
    running_ = std::nullopt;
  }
  std::erase_if(ready_queue_, [pid](const QueueItem& item) { return item.pid == pid; });
  burst_estimates_.erase(pid);
  return {};
}

bool SjfScheduler::should_preempt_on_arrival(core::Pid running_pid) const {
  if (!preemptive_ || ready_queue_.empty()) return false;
  std::uint64_t curr_burst = 10;
  if (auto it = burst_estimates_.find(running_pid); it != burst_estimates_.end()) {
    curr_burst = it->second;
  }
  auto best_it = std::min_element(ready_queue_.begin(), ready_queue_.end(), [](const QueueItem& a, const QueueItem& b) {
    return a.burst < b.burst;
  });
  return best_it != ready_queue_.end() && best_it->burst < curr_burst;
}

}  // namespace nvos::cpu
