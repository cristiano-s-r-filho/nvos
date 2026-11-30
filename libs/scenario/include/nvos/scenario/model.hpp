#pragma once

#include <cstdint>
#include <optional>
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
  std::optional<core::Tick>           deadline{std::nullopt};
  std::uint32_t                       num_pages{0};
  std::vector<core::InstructionToken> tape;
};

struct ScenarioConfig {
  std::string              name{"Default Scenario"};
  std::string              scheduler{"RoundRobin"};
  std::uint32_t            quantum{4};
  std::string              memory_policy{"Clock"};
  std::size_t              total_frames{64};
  std::size_t              tlb_capacity{8};
  std::uint32_t            context_switch_overhead{0};
  std::uint32_t            disk_cost{5};
  std::uint64_t            seed{42};
  core::Tick               max_ticks{1000};
  std::vector<ProcessSpec> processes;
};

}  // namespace nvos::scenario
