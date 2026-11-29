#pragma once

#include <string>
#include <vector>

#include "nvos/kernel/snapshot.hpp"

namespace nvos::trace {

class TraceExporter {
 public:
  static std::string to_json(const std::vector<kernel::TickSnapshot>& history);
};

}  // namespace nvos::trace
