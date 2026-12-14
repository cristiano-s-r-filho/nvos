#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>

#include "nvos/scenario/model.hpp"

namespace nvos::scenario {

struct ScenarioError {
  std::string message;
};

class ScenarioParser {
 public:
  static std::expected<ScenarioConfig, ScenarioError> from_file(
      const std::filesystem::path& path,
      std::optional<std::uint64_t> seed_override = std::nullopt);
  static std::expected<ScenarioConfig, ScenarioError> from_string(
      std::string_view toml_content,
      std::optional<std::uint64_t> seed_override = std::nullopt);
  static std::expected<ScenarioConfig, ScenarioError> from_json_string(
      std::string_view json_content,
      std::optional<std::uint64_t> seed_override = std::nullopt);
};

}  // namespace nvos::scenario
