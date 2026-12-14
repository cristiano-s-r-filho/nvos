#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <vector>

#include "nvos/cpu/scheduler.hpp"

namespace nvos::cpu {

// Shortest Job First (SJF) com suporte a modo preempivo (SRTF - Shortest Remaining Time First)
class SjfScheduler final : public Scheduler {
 public:
  explicit SjfScheduler(bool preemptive = false) noexcept : preemptive_(preemptive) {}

  [[nodiscard]] std::string_view name() const noexcept override {
    return preemptive_ ? "SRTF" : "SJF";
  }

  void set_remaining_burst(core::Pid pid, std::uint64_t burst) {
    burst_estimates_[pid] = burst;
  }

  void notify_process_metadata(core::Pid pid,
                               std::uint64_t remaining_cpu_ticks,
                               [[maybe_unused]] std::optional<core::Tick> deadline,
                               [[maybe_unused]] core::PriorityLevel priority) override {
    burst_estimates_[pid] = remaining_cpu_ticks;
  }

  void on_cpu_tick_consumed(core::Pid pid) override {
    if (auto it = burst_estimates_.find(pid); it != burst_estimates_.end() && it->second > 0) {
      --it->second;
    }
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
    std::uint64_t burst;
    core::Tick    enqueued_at;
  };

  bool                               preemptive_{false};
  std::vector<QueueItem>             ready_queue_;
  std::map<core::Pid, std::uint64_t> burst_estimates_;
  std::optional<core::Pid>           running_;
};

}  // namespace nvos::cpu
