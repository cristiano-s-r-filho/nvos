#pragma once

#include <cstdint>
#include <string>

#include "nvos/core/ids.hpp"
#include "nvos/core/tick.hpp"

namespace nvos::io {

enum class DeviceType {
  Disk,
  Timer,
  Network,
};

struct DeviceInterrupt {
  DeviceType    type;
  core::Pid     pid;
  std::uint64_t request_id;
};

}  // namespace nvos::io
