#include "nvos/scenario/parser.hpp"

#include <cctype>
#include <fstream>
#include <random>
#include <sstream>
#include <toml++/toml.hpp>
#include <nlohmann/json.hpp>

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
  } else if (op == "mem_write") {
    return core::MemoryWrite{arg.empty() ? 0u : static_cast<std::uint32_t>(std::stoul(arg, nullptr, 0))};
  } else if (op == "exit") {
    return core::Exit{arg.empty() ? 0 : std::stoi(arg)};
  }
  return core::Cpu{1};
}

// Converte a "tape" do formato JSON do PDF: ["CPU:5", "IO:3", "CPU:2", ...]
// Tokens conhecidos do PDF: "CPU:N" e "IO:N". Estende-se para os nossos tipos.
core::InstructionToken parse_pdf_token(const std::string& tok_str) {
  auto colon = tok_str.find(':');
  std::string op = tok_str.substr(0, colon);
  std::string arg = colon == std::string::npos ? "" : tok_str.substr(colon + 1);

  // Normaliza para case-insensitive
  for (auto& c : op) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

  if (op == "cpu") {
    return core::Cpu{arg.empty() ? 1u : static_cast<std::uint32_t>(std::stoul(arg))};
  } else if (op == "io" || op == "e/s" || op == "es") {
    // IO do PDF: tratamos como FileRead com fd=3 e bytes = N * 512 (simula bloqueio DMA)
    std::uint32_t ticks = arg.empty() ? 1u : static_cast<std::uint32_t>(std::stoul(arg));
    // Usamos um FileRead para gerar bloqueio de disco de ~ticks unidades de tempo
    return core::FileRead{core::FileDescriptor{3}, static_cast<std::size_t>(ticks * 512)};
  } else if (op == "alloc") {
    return core::Alloc{arg.empty() ? 64u : static_cast<std::size_t>(std::stoul(arg))};
  } else if (op == "sleep") {
    return core::Sleep{arg.empty() ? 1u : static_cast<std::uint32_t>(std::stoul(arg))};
  } else if (op == "mem_read") {
    return core::MemoryRead{arg.empty() ? 0u : static_cast<std::uint32_t>(std::stoul(arg, nullptr, 0))};
  } else if (op == "mem_write") {
    return core::MemoryWrite{arg.empty() ? 0u : static_cast<std::uint32_t>(std::stoul(arg, nullptr, 0))};
  } else if (op == "exit") {
    return core::Exit{arg.empty() ? 0 : std::stoi(arg)};
  }
  return core::Cpu{1};
}

}  // namespace

std::expected<ScenarioConfig, ScenarioError> ScenarioParser::from_file(
    const std::filesystem::path& path,
    std::optional<std::uint64_t> seed_override) {
  std::ifstream f(path);
  if (!f.is_open()) {
    return std::unexpected(ScenarioError{"Não foi possível abrir o ficheiro de cenário: " + path.string()});
  }
  std::stringstream ss;
  ss << f.rdbuf();
  std::string content = ss.str();

  // Auto-detecção: prioriza extensão (.json / .toml); fallback pelo primeiro caractere '{'
  auto ext = path.extension().string();
  for (auto& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  if (ext == ".json") {
    return from_json_string(content, seed_override);
  }
  if (ext == ".toml") {
    return from_string(content, seed_override);
  }

  std::size_t first_non_ws = content.find_first_not_of(" \t\r\n");
  if (first_non_ws != std::string::npos && content[first_non_ws] == '{') {
    return from_json_string(content, seed_override);
  }
  return from_string(content, seed_override);
}

std::expected<ScenarioConfig, ScenarioError> ScenarioParser::from_string(
    std::string_view toml_content,
    std::optional<std::uint64_t> seed_override) {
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
    cfg.context_switch_overhead = sec->at_path("context_switch_overhead").value_or(std::uint32_t{cfg.context_switch_overhead});
    cfg.disk_cost = sec->at_path("disk_cost").value_or(std::uint32_t{cfg.disk_cost});
    cfg.seed = sec->at_path("seed").value_or(std::uint64_t{cfg.seed});
    cfg.max_ticks = core::Tick{sec->at_path("max_ticks").value_or(std::uint64_t{cfg.max_ticks.value})};
  }
  if (seed_override.has_value()) {
    cfg.seed = *seed_override;
  }

  if (auto procs = tbl["process"].as_array()) {
    for (const auto& node : *procs) {
      if (const auto* ptbl = node.as_table()) {
        ProcessSpec p;
        p.name = ptbl->at_path("name").value_or(std::string("proc"));
        p.arrival = core::Tick{ptbl->at_path("arrival").value_or(std::uint64_t{0})};
        p.priority = core::PriorityLevel{static_cast<std::uint8_t>(ptbl->at_path("priority").value_or(std::uint64_t{0}))};

        if (auto dl = ptbl->at_path("deadline").value<std::uint64_t>()) {
          p.deadline = core::Tick{*dl};
        }
        p.num_pages = ptbl->at_path("num_pages").value_or(std::uint32_t{0});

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

std::expected<ScenarioConfig, ScenarioError> ScenarioParser::from_json_string(
    std::string_view json_content,
    std::optional<std::uint64_t> seed_override) {
  nlohmann::json root;
  try {
    root = nlohmann::json::parse(json_content);
  } catch (const nlohmann::json::parse_error& err) {
    return std::unexpected(ScenarioError{"Erro ao analisar JSON: " + std::string(err.what())});
  }

  ScenarioConfig cfg;

  // Formato do PDF: { "algoritmo", "quantum", "sobrecarga_contexto", "processos": [...] }
  if (root.contains("algoritmo")) {
    cfg.scheduler = root["algoritmo"].get<std::string>();
  } else if (root.contains("scheduler")) {
    cfg.scheduler = root["scheduler"].get<std::string>();
  }
  if (root.contains("quantum")) {
    cfg.quantum = root["quantum"].get<std::uint32_t>();
  }
  if (root.contains("sobrecarga_contexto")) {
    cfg.context_switch_overhead = root["sobrecarga_contexto"].get<std::uint32_t>();
  } else if (root.contains("context_switch_overhead")) {
    cfg.context_switch_overhead = root["context_switch_overhead"].get<std::uint32_t>();
  }
  if (root.contains("name")) {
    cfg.name = root["name"].get<std::string>();
  }
  if (root.contains("memory_policy")) {
    cfg.memory_policy = root["memory_policy"].get<std::string>();
  }
  if (root.contains("total_frames")) {
    cfg.total_frames = root["total_frames"].get<std::size_t>();
  } else if (root.contains("num_frames")) {
    cfg.total_frames = root["num_frames"].get<std::size_t>();
  } else if (root.contains("quadros")) {
    cfg.total_frames = root["quadros"].get<std::size_t>();
  }
  if (root.contains("tlb_capacity")) {
    cfg.tlb_capacity = root["tlb_capacity"].get<std::size_t>();
  }
  if (root.contains("custo_disco")) {
    cfg.disk_cost = root["custo_disco"].get<std::uint32_t>();
  } else if (root.contains("disk_cost")) {
    cfg.disk_cost = root["disk_cost"].get<std::uint32_t>();
  }
  if (root.contains("seed")) {
    cfg.seed = root["seed"].get<std::uint64_t>();
  }
  if (seed_override.has_value()) {
    cfg.seed = *seed_override;
  }
  if (root.contains("max_ticks")) {
    cfg.max_ticks = core::Tick{root["max_ticks"].get<std::uint64_t>()};
  }

  // PRNG determinístico (controlado por seed) para sorteio de páginas no modo VM bônus
  std::mt19937_64 page_rng(cfg.seed);

  // Lê processos (suporta formato oficial do PDF com "id"/"execucao" e formato estendido com "nome"/"sequencia")
  std::string procs_key = root.contains("processos") ? "processos" : "processes";
  if (root.contains(procs_key)) {
    for (const auto& pj : root[procs_key]) {
      ProcessSpec p;
      p.name = pj.value("id", pj.value("nome", pj.value("name", std::string("proc"))));
      p.arrival = core::Tick{pj.value("chegada", pj.value("arrival", std::uint64_t{0}))};
      p.priority = core::PriorityLevel{static_cast<std::uint8_t>(pj.value("prioridade", pj.value("priority", 1)))};

      if (pj.contains("deadline") && !pj["deadline"].is_null()) {
        p.deadline = core::Tick{pj["deadline"].get<std::uint64_t>()};
      } else if (pj.contains("prazo") && !pj["prazo"].is_null()) {
        p.deadline = core::Tick{pj["prazo"].get<std::uint64_t>()};
      }
      if (pj.contains("num_paginas")) {
        p.num_pages = pj["num_paginas"].get<std::uint32_t>();
      } else if (pj.contains("num_pages")) {
        p.num_pages = pj["num_pages"].get<std::uint32_t>();
      }

      // 1) Fita explícita: "sequencia" ou "tape"
      std::string tape_key = pj.contains("sequencia") ? "sequencia" : (pj.contains("tape") ? "tape" : "");
      if (!tape_key.empty() && pj[tape_key].is_array()) {
        for (const auto& t_node : pj[tape_key]) {
          if (t_node.is_string()) {
            p.tape.push_back(parse_pdf_token(t_node.get<std::string>()));
          } else if (t_node.is_object()) {
            std::string type = t_node.value("type", std::string("cpu"));
            if (type == "cpu" || type == "CPU") {
              p.tape.push_back(core::Cpu{t_node.value("ticks", std::uint32_t{1})});
            } else if (type == "io" || type == "IO") {
              std::uint32_t ticks = t_node.value("ticks", std::uint32_t{1});
              p.tape.push_back(core::FileRead{core::FileDescriptor{3}, static_cast<std::size_t>(ticks * 512)});
            } else if (type == "alloc") {
              p.tape.push_back(core::Alloc{t_node.value("bytes", std::size_t{64})});
            } else if (type == "sleep") {
              p.tape.push_back(core::Sleep{t_node.value("ticks", std::uint32_t{1})});
            } else if (type == "exit") {
              p.tape.push_back(core::Exit{t_node.value("code", std::int32_t{0})});
            }
          }
        }
      } else if (pj.contains("execucao") || pj.contains("execution")) {
        // 2) Formato oficial do PDF: "execucao": N (e opcionalmente "num_paginas": K)
        std::uint32_t exec_ticks = pj.value("execucao", pj.value("execution", std::uint32_t{1}));
        if (p.num_pages > 0) {
          for (std::uint32_t step = 0; step < exec_ticks; ++step) {
            std::uint32_t vpn = static_cast<std::uint32_t>(page_rng() % p.num_pages);
            p.tape.push_back(core::MemoryRead{vpn * 4096u});
          }
        } else {
          p.tape.push_back(core::Cpu{exec_ticks});
        }
      }

      cfg.processes.push_back(std::move(p));
    }
  }

  return cfg;
}

}  // namespace nvos::scenario
