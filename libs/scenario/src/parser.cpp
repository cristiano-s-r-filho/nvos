#include "nvos/scenario/parser.hpp"

#include <fstream>
#include <sstream>
#include <toml++/toml.hpp>

namespace nvos::scenario {

namespace {

core::InstructionToken parse_token_table(const toml::table& tbl) {
  std::string type = tbl["type"].value_or<std::string>("cpu");
  if (type == "cpu") {
    std::uint32_t ticks = tbl["ticks"].value_or<std::uint32_t>(1);
    return core::Cpu{ticks};
  } else if (type == "alloc") {
    std::size_t bytes = tbl["bytes"].value_or<std::size_t>(64);
    return core::Alloc{bytes};
  } else if (type == "free") {
    std::uint32_t bid = tbl["block_id"].value_or<std::uint32_t>(0);
    return core::Free{core::HeapBlockId{bid}};
  } else if (type == "mem_read") {
    std::uint32_t addr = tbl["addr"].value_or<std::uint32_t>(0);
    return core::MemoryRead{addr};
  } else if (type == "mem_write") {
    std::uint32_t addr = tbl["addr"].value_or<std::uint32_t>(0);
    return core::MemoryWrite{addr};
  } else if (type == "sleep") {
    std::uint32_t ticks = tbl["ticks"].value_or(std::uint32_t{1});
    return core::Sleep{ticks};
  } else if (type == "file_read") {
    std::uint32_t fd = tbl["fd"].value_or(std::uint32_t{3});
    std::size_t bytes = tbl["bytes"].value_or(std::size_t{512});
    return core::FileRead{core::FileDescriptor{fd}, bytes};
  } else if (type == "file_write") {
    std::uint32_t fd = tbl["fd"].value_or(std::uint32_t{3});
    std::size_t bytes = tbl["bytes"].value_or(std::size_t{512});
    return core::FileWrite{core::FileDescriptor{fd}, bytes};
  } else if (type == "exit") {
    std::int32_t code = tbl["code"].value_or<std::int32_t>(0);
    return core::Exit{code};
  }
  return core::Cpu{1};
}

core::InstructionToken parse_token_string(std::string_view str) {
  auto colon = str.find(':');
  std::string op = std::string(colon == std::string_view::npos ? str : str.substr(0, colon));
  std::string arg = colon == std::string_view::npos ? "" : std::string(str.substr(colon + 1));

  if (op == "cpu") {
    return core::Cpu{arg.empty() ? 1u : static_cast<std::uint32_t>(std::stoul(arg))};
  } else if (op == "alloc") {
    return core::Alloc{arg.empty() ? 64u : static_cast<std::size_t>(std::stoul(arg))};
  } else if (op == "sleep") {
    return core::Sleep{arg.empty() ? 1u : static_cast<std::uint32_t>(std::stoul(arg))};
  } else if (op == "mem_read") {
    return core::MemoryRead{arg.empty() ? 0u : static_cast<std::uint32_t>(std::stoul(arg, nullptr, 0))};
  } else if (op == "exit") {
    return core::Exit{arg.empty() ? 0 : std::stoi(arg)};
  }
  return core::Cpu{1};
}

}  // namespace

std::expected<ScenarioConfig, ScenarioError> ScenarioParser::from_file(const std::filesystem::path& path) {
  std::ifstream f(path);
  if (!f.is_open()) {
    return std::unexpected(ScenarioError{"Não foi possível abrir o ficheiro de cenário: " + path.string()});
  }
  std::stringstream ss;
  ss << f.rdbuf();
  return from_string(ss.str());
}

std::expected<ScenarioConfig, ScenarioError> ScenarioParser::from_string(std::string_view toml_content) {
  toml::table tbl;
  try {
    tbl = toml::parse(toml_content);
  } catch (const toml::parse_error& err) {
    return std::unexpected(ScenarioError{std::string(err.description())});
  }

  ScenarioConfig cfg;

  if (auto sec = tbl["scenario"].as_table()) {
    cfg.name = sec->at_path("name").value_or(std::string(cfg.name));
    cfg.scheduler = sec->at_path("scheduler").value_or(std::string(cfg.scheduler));
    cfg.quantum = sec->at_path("quantum").value_or(std::uint32_t{cfg.quantum});
    cfg.memory_policy = sec->at_path("memory_policy").value_or(std::string(cfg.memory_policy));
    cfg.total_frames = sec->at_path("total_frames").value_or(std::size_t{cfg.total_frames});
    cfg.tlb_capacity = sec->at_path("tlb_capacity").value_or(std::size_t{cfg.tlb_capacity});
    cfg.max_ticks = core::Tick{sec->at_path("max_ticks").value_or(std::uint64_t{cfg.max_ticks.value})};
  }

  if (auto procs = tbl["process"].as_array()) {
    for (const auto& node : *procs) {
      if (const auto* ptbl = node.as_table()) {
        ProcessSpec p;
        p.name = ptbl->at_path("name").value_or(std::string("proc"));
        p.arrival = core::Tick{ptbl->at_path("arrival").value_or(std::uint64_t{0})};
        p.priority = core::PriorityLevel{static_cast<std::uint8_t>(ptbl->at_path("priority").value_or(std::uint64_t{0}))};

        if (auto tape_arr = ptbl->at_path("tape").as_array()) {
          for (const auto& t_node : *tape_arr) {
            if (const auto* t_tbl = t_node.as_table()) {
              p.tape.push_back(parse_token_table(*t_tbl));
            } else if (auto t_str = t_node.value<std::string>()) {
              p.tape.push_back(parse_token_string(*t_str));
            }
          }
        }
        cfg.processes.push_back(std::move(p));
      }
    }
  }

  return cfg;
}

}  // namespace nvos::scenario
