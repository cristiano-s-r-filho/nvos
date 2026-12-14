#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <vector>

#include "nvos/cpu/scheduler.hpp"

namespace nvos::cpu {

// Multi-Level Feedback Queue (MLFQ)
// Respeita as 5 regras de Remzi OSTEP / Tanenbaum:
// Regra 1: Se Prioridade(A) > Prioridade(B), A corre.
// Regra 2: Se Prioridade(A) == Prioridade(B), correm em Round Robin com o quantum do nível.
// Regra 3: Novo processo entra na fila de prioridade máxima (Q0).
// Regra 4: Ao esgotar o quantum do nível i, o processo é despromovido para Qi+1.
// Regra 5 (Boost Periódico): A cada S ticks, todos os processos voltam para Q0 contra inanição.
class MlfqScheduler final : public Scheduler {
 public:
  struct QueueConfig {
    std::uint32_t quantum;
  };

  explicit MlfqScheduler(std::vector<QueueConfig> levels = {{2}, {4}, {8}, {16}},
                         std::uint64_t boost_interval = 500) noexcept
      : levels_(std::move(levels)), boost_interval_(boost_interval) {
    queues_.resize(levels_.size());
  }

  [[nodiscard]] std::string_view name() const noexcept override { return "MLFQ"; }

  std::expected<void, SchedulerError> add_process(core::Pid pid, core::PriorityLevel priority) override;
  std::expected<std::optional<core::Pid>, SchedulerError> schedule_next(core::Tick current_tick) override;
  std::expected<SchedulingAction, SchedulerError> tick(std::optional<core::Pid> running_pid) override;
  std::expected<void, SchedulerError> on_process_blocked(core::Pid pid) override;
  std::expected<void, SchedulerError> on_process_terminated(core::Pid pid) override;
  [[nodiscard]] bool has_ready_processes() const noexcept override {
    for (const auto& q : queues_) {
      if (!q.empty()) return true;
    }
    return false;
  }
  void on_idle_tick() override;

  [[nodiscard]] std::size_t level_count() const noexcept { return levels_.size(); }
  [[nodiscard]] std::size_t process_level(core::Pid pid) const {
    auto it = process_info_.find(pid);
    return it != process_info_.end() ? it->second.level : 0;
  }

 private:
  struct ProcessEntry {
    std::size_t   level{0};
    std::uint32_t quantum_used{0};
  };

  void apply_priority_boost();

  std::vector<QueueConfig>          levels_;
  std::uint64_t                     boost_interval_{500};
  std::uint64_t                     ticks_since_boost_{0};
  std::vector<std::deque<core::Pid>> queues_;
  std::map<core::Pid, ProcessEntry> process_info_;
  std::optional<core::Pid>          running_;
};

}  // namespace nvos::cpu
