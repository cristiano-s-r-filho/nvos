#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <vector>

#include "nvos/cpu/scheduler.hpp"

namespace nvos::cpu {

// Escalonador Autoral: ADAPT-OS (Adaptive Deadline, Aging & Burst Heuristic).
// Combina heurística multi-critério (menor custo = maior urgência):
//   score = w_slack * slack_normalizado + w_rem * remaining + w_prio * priority - w_age * wait_age
// Com histerese de preempção para evitar trocas de contexto excessivas.
class AutoralScheduler final : public Scheduler {
 public:
  [[nodiscard]] std::string_view name() const noexcept override { return "Autoral (ADAPT-OS)"; }

  void on_tick_begin(core::Tick now) override { current_tick_ = now; }

  void notify_process_metadata(core::Pid pid,
                               std::uint64_t remaining_cpu_ticks,
                               std::optional<core::Tick> deadline,
                               core::PriorityLevel priority) override;

  void on_cpu_tick_consumed(core::Pid pid) override;

  std::expected<void, SchedulerError> add_process(core::Pid pid, core::PriorityLevel priority) override;
  std::expected<std::optional<core::Pid>, SchedulerError> schedule_next(core::Tick current_tick) override;
  std::expected<SchedulingAction, SchedulerError> tick(std::optional<core::Pid> running_pid) override;
  std::expected<void, SchedulerError> on_process_blocked(core::Pid pid) override;
  std::expected<void, SchedulerError> on_process_terminated(core::Pid pid) override;
  [[nodiscard]] bool should_preempt_on_arrival(core::Pid running_pid) const override;

 private:
  struct ProcessMeta {
    std::uint64_t             remaining_cpu{10};
    std::optional<core::Tick> deadline;
    core::PriorityLevel       priority{1};
    core::Tick                enqueued_at{0};
  };

  [[nodiscard]] double compute_score(core::Pid pid, core::Tick now) const;

  core::Tick                      current_tick_{0};
  std::vector<core::Pid>          ready_queue_;
  std::map<core::Pid, ProcessMeta> meta_;
  std::optional<core::Pid>        running_;
};

}  // namespace nvos::cpu
