#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "nvos/core/ids.hpp"
#include "nvos/core/process.hpp"
#include "nvos/core/tick.hpp"

namespace nvos::kernel {

struct ProcessSnapshot {
  core::Pid            pid;
  std::string          name;
  core::StateKind      state;
  std::size_t          program_counter;
  std::uint32_t        token_progress;
  std::uint64_t        cpu_time;
  bool                 deadline_missed{false};
};

struct TickSnapshot {
  core::Tick                   tick;
  std::optional<core::Pid>     running_pid;
  bool                         is_context_switch{false};
  std::vector<core::Pid>       ready_pids;
  std::vector<core::Pid>       blocked_pids;
  std::vector<core::Pid>       sleeping_pids;
  std::vector<core::Pid>       terminated_pids;
  std::vector<core::Pid>       deadline_missed_pids;
  std::vector<ProcessSnapshot> process_states;
  std::vector<std::string>     events;
};

}  // namespace nvos::kernel
