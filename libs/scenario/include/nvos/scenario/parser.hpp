#pragma once

#include <expected>
#include <filesystem>
#include <string>

#include "nvos/scenario/model.hpp"

namespace nvos::scenario {

struct ScenarioError {
  std::string message;
};

class ScenarioParser {
 public:
  static std::expected<ScenarioConfig, ScenarioError> from_file(const std::filesystem::path& path);
  static std::expected<ScenarioConfig, ScenarioError> from_string(std::string_view toml_content);
  static std::expected<ScenarioConfig, ScenarioError> from_json_string(std::string_view json_content);
};

}  // namespace nvos::scenario
