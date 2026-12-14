#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <vector>

#include "nvos/cpu/scheduler.hpp"

namespace nvos::cpu {

// Escalonador Autoral: ADAPT-OS (Adaptive Deadline, Aging & Burst Heuristic).
// Inspirado em funções de avaliação heurística multi-critério de IA (menor score = maior urgência):
//   score(p, t) = 2.5 * slack(p, t) + 1.2 * rem(p) + 3.0 * prio(p) - 1.5 * wait_age(p, t)
// Onde slack(p, t) = deadline(p) - t - rem(p) (ou constante neutra 50.0 se sem deadline).
// Incorpora banda de histerese adaptativa ao custo de sobrecarga de contexto:
//   H(c_ctx) = 2.0 + 3.5 * c_ctx
// Só preempta o processo ativo se score(melhor_pronto) + H(c_ctx) < score(ativo),
// suprimindo thrashing automaticamente quando o custo de troca de contexto cresce.
class AutoralScheduler final : public Scheduler {
 public:
  explicit AutoralScheduler(std::uint32_t context_switch_overhead = 0) noexcept
      : context_switch_overhead_(context_switch_overhead) {}

  [[nodiscard]] std::string_view name() const noexcept override { return "Autoral (ADAPT-OS)"; }

  void set_context_switch_overhead(std::uint32_t overhead_ticks) noexcept override {
    context_switch_overhead_ = overhead_ticks;
  }

  [[nodiscard]] double preemption_hysteresis() const noexcept {
    return 2.0 + 3.5 * static_cast<double>(context_switch_overhead_);
  }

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
  [[nodiscard]] bool has_ready_processes() const noexcept override { return !ready_queue_.empty(); }
  [[nodiscard]] bool should_preempt_on_arrival(core::Pid running_pid) const override;

 private:
  struct ProcessMeta {
    std::uint64_t             remaining_cpu{10};
    std::optional<core::Tick> deadline;
    core::PriorityLevel       priority{1};
    core::Tick                enqueued_at{0};
  };

  [[nodiscard]] double compute_score(core::Pid pid, core::Tick now) const;

  std::uint32_t                   context_switch_overhead_{0};
  core::Tick                      current_tick_{0};
  std::vector<core::Pid>          ready_queue_;
  std::map<core::Pid, ProcessMeta> meta_;
  std::optional<core::Pid>        running_;
};

}  // namespace nvos::cpu
