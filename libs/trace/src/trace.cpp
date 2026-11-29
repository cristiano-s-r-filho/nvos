#include "nvos/trace/trace.hpp"

#include <nlohmann/json.hpp>

namespace nvos::trace {

std::string TraceExporter::to_json(const std::vector<kernel::TickSnapshot>& history) {
  nlohmann::json root = nlohmann::json::array();
  for (const auto& snap : history) {
    nlohmann::json s;
    s["tick"] = snap.tick.value;
    if (snap.running_pid.has_value()) {
      s["running_pid"] = snap.running_pid->value;
    } else {
      s["running_pid"] = nullptr;
    }
    s["events"] = snap.events;
    root.push_back(s);
  }
  return root.dump(2);
}

}  // namespace nvos::trace
