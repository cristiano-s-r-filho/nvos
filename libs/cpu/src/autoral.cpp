#include "nvos/cpu/autoral.hpp"

#include <algorithm>

namespace nvos::cpu {

void AutoralScheduler::notify_process_metadata(core::Pid pid,
                                               std::uint64_t remaining_cpu_ticks,
                                               std::optional<core::Tick> deadline,
                                               core::PriorityLevel priority) {
  auto& m = meta_[pid];
  m.remaining_cpu = remaining_cpu_ticks;
  m.deadline = deadline;
  m.priority = priority;
}

void AutoralScheduler::on_cpu_tick_consumed(core::Pid pid) {
  if (auto it = meta_.find(pid); it != meta_.end() && it->second.remaining_cpu > 0) {
    --it->second.remaining_cpu;
  }
}

double AutoralScheduler::compute_score(core::Pid pid, core::Tick now) const {
  auto it = meta_.find(pid);
  if (it == meta_.end()) return 1e9;
  const auto& m = it->second;

  // 1. Componente de folga (slack) em relação ao deadline
  double slack_term = 50.0;
  if (m.deadline.has_value()) {
    const double slack = static_cast<double>(m.deadline->value) -
                         static_cast<double>(now.value) -
                         static_cast<double>(m.remaining_cpu);
    // Folga negativa ou zero -> urgência máxima (termo negativo forte)
    slack_term = slack * 2.5;
  }

  // 2. Componente de tempo restante (favorece jobs curtos para melhorar turnaround)
  const double rem_term = static_cast<double>(m.remaining_cpu) * 1.2;

  // 3. Componente de prioridade estática
  const double prio_term = static_cast<double>(m.priority.value) * 3.0;

  // 4. Aging para prevenir inanição (quanto mais tempo esperando, menor o score)
  const double wait_age = now.value >= m.enqueued_at.value
                              ? static_cast<double>(now.value - m.enqueued_at.value)
                              : 0.0;
  const double aging_bonus = wait_age * 1.5;

  return slack_term + rem_term + prio_term - aging_bonus;
}

std::expected<void, SchedulerError> AutoralScheduler::add_process(core::Pid pid, core::PriorityLevel priority) {
  if (std::find(ready_queue_.begin(), ready_queue_.end(), pid) != ready_queue_.end()) {
    return std::unexpected(SchedulerError::duplicate(pid));
  }

  auto& m = meta_[pid];
  m.priority = priority;
  m.enqueued_at = current_tick_;
  ready_queue_.push_back(pid);
  return {};
}

std::expected<std::optional<core::Pid>, SchedulerError> AutoralScheduler::schedule_next(core::Tick current_tick) {
  current_tick_ = current_tick;
  if (ready_queue_.empty()) {
    running_ = std::nullopt;
    return std::nullopt;
  }

  auto best_it = std::min_element(ready_queue_.begin(), ready_queue_.end(),
                                  [this, current_tick](core::Pid a, core::Pid b) {
                                    const double sa = compute_score(a, current_tick);
                                    const double sb = compute_score(b, current_tick);
                                    if (sa != sb) return sa < sb;
                                    return a < b;
                                  });

  core::Pid next = *best_it;
  ready_queue_.erase(best_it);
  running_ = next;
  return next;
}

std::expected<SchedulingAction, SchedulerError> AutoralScheduler::tick(std::optional<core::Pid> running_pid) {
  if (!running_pid.has_value() || ready_queue_.empty()) {
    return SchedulingAction::Continue;
  }

  const double curr_score = compute_score(*running_pid, current_tick_);
  auto best_it = std::min_element(ready_queue_.begin(), ready_queue_.end(),
                                  [this](core::Pid a, core::Pid b) {
                                    return compute_score(a, current_tick_) < compute_score(b, current_tick_);
                                  });

  // Histerese adaptativa H(c_ctx) = 2.0 + 3.5 * sobrecarga_contexto para suprimir thrashing
  const double hysteresis = preemption_hysteresis();
  if (best_it != ready_queue_.end() && (compute_score(*best_it, current_tick_) + hysteresis) < curr_score) {
    return SchedulingAction::Preempt;
  }

  return SchedulingAction::Continue;
}

std::expected<void, SchedulerError> AutoralScheduler::on_process_blocked(core::Pid pid) {
  if (running_ == pid) {
    running_ = std::nullopt;
  }
  std::erase(ready_queue_, pid);
  return {};
}

std::expected<void, SchedulerError> AutoralScheduler::on_process_terminated(core::Pid pid) {
  if (running_ == pid) {
    running_ = std::nullopt;
  }
  std::erase(ready_queue_, pid);
  meta_.erase(pid);
  return {};
}

bool AutoralScheduler::should_preempt_on_arrival(core::Pid running_pid) const {
  if (ready_queue_.empty()) return false;
  const double curr_score = compute_score(running_pid, current_tick_);
  const double hysteresis = preemption_hysteresis();
  for (core::Pid p : ready_queue_) {
    if ((compute_score(p, current_tick_) + hysteresis) < curr_score) {
      return true;
    }
  }
  return false;
}

}  // namespace nvos::cpu
