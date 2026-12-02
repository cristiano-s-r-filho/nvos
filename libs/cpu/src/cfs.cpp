#include "nvos/cpu/cfs.hpp"

#include <algorithm>
#include <cmath>

namespace nvos::cpu {

double CfsScheduler::weight_for(core::PriorityLevel priority) noexcept {
  const double exponent = priority.value > 0 ? static_cast<double>(priority.value - 1) : 0.0;
  return std::pow(1.25, exponent);
}

void CfsScheduler::notify_process_metadata(core::Pid pid,
                                           [[maybe_unused]] std::uint64_t remaining_cpu_ticks,
                                           [[maybe_unused]] std::optional<core::Tick> deadline,
                                           core::PriorityLevel priority) {
  auto it = process_info_.find(pid);
  if (it == process_info_.end()) {
    process_info_[pid] = ProcessEntry{weight_for(priority), static_cast<double>(current_tick_.value)};
  } else {
    it->second.weight = weight_for(priority);
  }
}

void CfsScheduler::on_cpu_tick_consumed(core::Pid pid) {
  auto it = process_info_.find(pid);
  if (it != process_info_.end()) {
    it->second.vruntime += 1.0 * it->second.weight;
  }
}

std::expected<void, SchedulerError> CfsScheduler::add_process(core::Pid pid, core::PriorityLevel priority) {
  if (std::find(ready_queue_.begin(), ready_queue_.end(), pid) != ready_queue_.end()) {
    return std::unexpected(SchedulerError::duplicate(pid));
  }

  if (auto it = process_info_.find(pid); it == process_info_.end()) {
    process_info_[pid] = ProcessEntry{weight_for(priority), static_cast<double>(current_tick_.value)};
  } else {
    it->second.weight = weight_for(priority);
  }

  ready_queue_.push_back(pid);
  return {};
}

std::expected<std::optional<core::Pid>, SchedulerError> CfsScheduler::schedule_next(core::Tick current_tick) {
  current_tick_ = current_tick;
  if (ready_queue_.empty()) {
    running_ = std::nullopt;
    return std::nullopt;
  }

  auto best_it = std::min_element(ready_queue_.begin(), ready_queue_.end(),
                                  [this](core::Pid a, core::Pid b) {
                                    const double va = process_info_[a].vruntime;
                                    const double vb = process_info_[b].vruntime;
                                    if (std::abs(va - vb) > 1e-9) return va < vb;
                                    return a < b;
                                  });

  core::Pid next = *best_it;
  ready_queue_.erase(best_it);
  running_ = next;
  return next;
}

std::expected<SchedulingAction, SchedulerError> CfsScheduler::tick(std::optional<core::Pid> running_pid) {
  if (!running_pid.has_value() || ready_queue_.empty()) {
    return SchedulingAction::Continue;
  }

  const double curr_v = process_info_[*running_pid].vruntime;
  auto best_it = std::min_element(ready_queue_.begin(), ready_queue_.end(),
                                  [this](core::Pid a, core::Pid b) {
                                    return process_info_[a].vruntime < process_info_[b].vruntime;
                                  });

  if (best_it != ready_queue_.end() && (process_info_[*best_it].vruntime + 1e-9) < curr_v) {
    return SchedulingAction::Preempt;
  }

  return SchedulingAction::Continue;
}

std::expected<void, SchedulerError> CfsScheduler::on_process_blocked(core::Pid pid) {
  if (running_ == pid) {
    running_ = std::nullopt;
  }
  std::erase(ready_queue_, pid);
  return {};
}

std::expected<void, SchedulerError> CfsScheduler::on_process_terminated(core::Pid pid) {
  if (running_ == pid) {
    running_ = std::nullopt;
  }
  std::erase(ready_queue_, pid);
  process_info_.erase(pid);
  return {};
}

bool CfsScheduler::should_preempt_on_arrival(core::Pid running_pid) const {
  if (ready_queue_.empty()) return false;
  auto curr_it = process_info_.find(running_pid);
  if (curr_it == process_info_.end()) return false;
  const double curr_v = curr_it->second.vruntime;
  for (core::Pid p : ready_queue_) {
    auto it = process_info_.find(p);
    if (it != process_info_.end() && (it->second.vruntime + 1e-9) < curr_v) {
      return true;
    }
  }
  return false;
}

}  // namespace nvos::cpu
