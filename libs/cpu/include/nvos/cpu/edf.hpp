#pragma once

#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <vector>

#include "nvos/cpu/scheduler.hpp"

namespace nvos::cpu {

// Earliest Deadline First (EDF) - Preemptivo.
// Seleciona sempre o processo pronto com menor deadline absoluto.
class EdfScheduler final : public Scheduler {
 public:
  [[nodiscard]] std::string_view name() const noexcept override { return "EDF"; }

  void notify_process_metadata(core::Pid pid,
                               [[maybe_unused]] std::uint64_t remaining_cpu_ticks,
                               std::optional<core::Tick> deadline,
                               [[maybe_unused]] core::PriorityLevel priority) override {
    deadlines_[pid] = deadline ? deadline->value : std::numeric_limits<std::uint64_t>::max();
  }

  std::expected<void, SchedulerError> add_process(core::Pid pid, core::PriorityLevel priority) override;
  std::expected<std::optional<core::Pid>, SchedulerError> schedule_next(core::Tick current_tick) override;
  std::expected<SchedulingAction, SchedulerError> tick(std::optional<core::Pid> running_pid) override;
  std::expected<void, SchedulerError> on_process_blocked(core::Pid pid) override;
  std::expected<void, SchedulerError> on_process_terminated(core::Pid pid) override;
  [[nodiscard]] bool has_ready_processes() const noexcept override { return !ready_queue_.empty(); }
  [[nodiscard]] bool should_preempt_on_arrival(core::Pid running_pid) const override;

 private:
  struct QueueItem {
    core::Pid     pid;
    std::uint64_t deadline;
  };

  std::vector<QueueItem>             ready_queue_;
  std::map<core::Pid, std::uint64_t> deadlines_;
  std::optional<core::Pid>           running_;
};

}  // namespace nvos::cpu
