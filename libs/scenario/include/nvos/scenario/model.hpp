#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "nvos/core/ids.hpp"
#include "nvos/core/process.hpp"
#include "nvos/core/tick.hpp"

namespace nvos::scenario {

struct ProcessSpec {
  std::string                         name;
  core::Tick                          arrival{0};
  core::PriorityLevel                 priority{0};
  std::vector<core::InstructionToken> tape;
};

struct ScenarioConfig {
  std::string              name{"Default Scenario"};
  std::string              scheduler{"RoundRobin"};
  std::uint32_t            quantum{4};
  std::string              memory_policy{"Clock"};
  std::size_t              total_frames{64};
  std::size_t              tlb_capacity{8};
  core::Tick               max_ticks{1000};
  std::vector<ProcessSpec> processes;
};

}  // namespace nvos::scenario
