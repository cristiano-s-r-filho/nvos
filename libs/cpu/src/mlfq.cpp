#include "nvos/cpu/mlfq.hpp"

#include <algorithm>

namespace nvos::cpu {

void MlfqScheduler::apply_priority_boost() {
  // Regra 5: Todos os processos em todas as filas voltam para Q0
  std::deque<core::Pid> all_ready;
  for (auto& q : queues_) {
    while (!q.empty()) {
      all_ready.push_back(q.front());
      q.pop_front();
    }
  }

  for (core::Pid pid : all_ready) {
    process_info_[pid].level = 0;
    process_info_[pid].quantum_used = 0;
    queues_[0].push_back(pid);
  }

  // Se houver processo a correr, reseta nível também
  if (running_.has_value()) {
    process_info_[*running_].level = 0;
    process_info_[*running_].quantum_used = 0;
  }
}

std::expected<void, SchedulerError> MlfqScheduler::add_process(core::Pid pid, [[maybe_unused]] core::PriorityLevel priority) {
  // Verifica se já está presente em alguma fila
  for (const auto& q : queues_) {
    if (std::find(q.begin(), q.end(), pid) != q.end()) {
      return std::unexpected(SchedulerError::duplicate(pid));
    }
  }

  // Regra 3: Novo processo entra em Q0 (prioridade máxima)
  std::size_t level = 0;
  if (auto it = process_info_.find(pid); it != process_info_.end()) {
    level = it->second.level;  // se foi acordado de bloqueio, mantém nível
  } else {
    process_info_[pid] = ProcessEntry{0, 0};
  }

  queues_[level].push_back(pid);
  return {};
}

std::expected<std::optional<core::Pid>, SchedulerError> MlfqScheduler::schedule_next([[maybe_unused]] core::Tick current_tick) {
  // Regra 1: Varre das filas de maior prioridade (Q0) para menor
  for (std::size_t i = 0; i < queues_.size(); ++i) {
    if (!queues_[i].empty()) {
      core::Pid next = queues_[i].front();
      queues_[i].pop_front();
      running_ = next;
      return next;
    }
  }

  running_ = std::nullopt;
  return std::nullopt;
}

std::expected<SchedulingAction, SchedulerError> MlfqScheduler::tick(std::optional<core::Pid> running_pid) {
  ++ticks_since_boost_;
  if (boost_interval_ > 0 && ticks_since_boost_ >= boost_interval_) {
    ticks_since_boost_ = 0;
    apply_priority_boost();
  }

  if (!running_pid.has_value()) {
    return SchedulingAction::Continue;
  }

  auto& info = process_info_[*running_pid];
  ++info.quantum_used;

  std::uint32_t current_level_quantum = levels_[info.level].quantum;
  if (info.quantum_used >= current_level_quantum) {
    // Regra 4: Despromoção de nível
    info.quantum_used = 0;
    if (info.level + 1 < levels_.size()) {
      info.level += 1;
    }
    return SchedulingAction::Preempt;
  }

  return SchedulingAction::Continue;
}

std::expected<void, SchedulerError> MlfqScheduler::on_process_blocked(core::Pid pid) {
  if (running_ == pid) {
    running_ = std::nullopt;
  }
  for (auto& q : queues_) {
    std::erase(q, pid);
  }
  return {};
}

std::expected<void, SchedulerError> MlfqScheduler::on_process_terminated(core::Pid pid) {
  if (running_ == pid) {
    running_ = std::nullopt;
  }
  for (auto& q : queues_) {
    std::erase(q, pid);
  }
  process_info_.erase(pid);
  return {};
}

void MlfqScheduler::on_idle_tick() {
  ++ticks_since_boost_;
  if (boost_interval_ > 0 && ticks_since_boost_ >= boost_interval_) {
    ticks_since_boost_ = 0;
    apply_priority_boost();
  }
}

}  // namespace nvos::cpu
