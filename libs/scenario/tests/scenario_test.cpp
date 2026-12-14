#include <catch2/catch_test_macros.hpp>

#include "nvos/scenario/parser.hpp"

using namespace nvos::scenario;
using namespace nvos::core;

TEST_CASE("ScenarioParser: lê TOML estruturado com fita de instruções", "[scenario]") {
  const char* toml_str = R"(
[scenario]
name = "Teste de Carga"
scheduler = "RoundRobin"
quantum = 3
context_switch_overhead = 1
disk_cost = 7
max_ticks = 200

[[process]]
name = "p_cpu"
arrival = 0
priority = 0
deadline = 25
num_pages = 4
tape = [
  { type = "cpu", ticks = 5 },
  { type = "alloc", bytes = 128 },
  { type = "sleep", ticks = 2 },
  { type = "exit", code = 0 }
]

[[process]]
name = "p_io"
arrival = 1
priority = 1
tape = [
  "cpu:4",
  "sleep:1",
  "cpu:2"
]
)";

  auto res = ScenarioParser::from_string(toml_str);
  REQUIRE(res.has_value());
  const auto& cfg = *res;

  REQUIRE(cfg.name == "Teste de Carga");
  REQUIRE(cfg.scheduler == "RoundRobin");
  REQUIRE(cfg.quantum == 3);
  REQUIRE(cfg.context_switch_overhead == 1);
  REQUIRE(cfg.disk_cost == 7);
  REQUIRE(cfg.max_ticks == Tick{200});

  REQUIRE(cfg.processes.size() == 2);
  REQUIRE(cfg.processes[0].name == "p_cpu");
  REQUIRE(cfg.processes[0].deadline == Tick{25});
  REQUIRE(cfg.processes[0].num_pages == 4);
  REQUIRE(cfg.processes[0].tape.size() == 4);

  REQUIRE(cfg.processes[1].name == "p_io");
  REQUIRE_FALSE(cfg.processes[1].deadline.has_value());
  REQUIRE(cfg.processes[1].tape.size() == 3);
}

TEST_CASE("ScenarioParser: lê formato JSON da especificação do PDF", "[scenario][json]") {
  const char* json_str = R"({
    "name": "Cenario PDF",
    "algoritmo": "EDF",
    "quantum": 2,
    "sobrecarga_contexto": 1,
    "custo_disco": 6,
    "seed": 123,
    "processos": [
      {
        "nome": "P1",
        "chegada": 0,
        "prioridade": 1,
        "prazo": 15,
        "num_paginas": 3,
        "sequencia": ["CPU:5", "IO:2", "CPU:3"]
      },
      {
        "nome": "P2",
        "chegada": 2,
        "prioridade": 2,
        "deadline": 20,
        "sequencia": ["CPU:4"]
      }
    ]
  })";

  auto res = ScenarioParser::from_json_string(json_str);
  REQUIRE(res.has_value());
  const auto& cfg = *res;

  REQUIRE(cfg.name == "Cenario PDF");
  REQUIRE(cfg.scheduler == "EDF");
  REQUIRE(cfg.quantum == 2);
  REQUIRE(cfg.context_switch_overhead == 1);
  REQUIRE(cfg.disk_cost == 6);
  REQUIRE(cfg.seed == 123);
  REQUIRE(cfg.processes.size() == 2);

  REQUIRE(cfg.processes[0].name == "P1");
  REQUIRE(cfg.processes[0].arrival == Tick{0});
  REQUIRE(cfg.processes[0].priority == PriorityLevel{1});
  REQUIRE(cfg.processes[0].deadline == Tick{15});
  REQUIRE(cfg.processes[0].num_pages == 3);
  REQUIRE(cfg.processes[0].tape.size() == 3);

  REQUIRE(cfg.processes[1].name == "P2");
  REQUIRE(cfg.processes[1].arrival == Tick{2});
  REQUIRE(cfg.processes[1].priority == PriorityLevel{2});
  REQUIRE(cfg.processes[1].deadline == Tick{20});
  REQUIRE(cfg.processes[1].tape.size() == 1);
}

TEST_CASE("ScenarioParser: lê JSON exato da página 4 do PDF (id, execucao, num_paginas, seed)", "[scenario][json][pdf]") {
  const char* pdf_json = R"({
    "quantum": 2,
    "sobrecarga_contexto": 1,
    "custo_disco": 3,
    "seed": 42,
    "processos": [
      {"id":"P1","chegada":0,"execucao":5,"deadline":8,"prioridade":2,"num_paginas":6},
      {"id":"P2","chegada":1,"execucao":4,"deadline":12,"prioridade":1,"num_paginas":4},
      {"id":"P3","chegada":3,"execucao":6,"deadline":14,"prioridade":3,"num_paginas":3}
    ]
  })";

  auto r1 = ScenarioParser::from_json_string(pdf_json);
  auto r2 = ScenarioParser::from_json_string(pdf_json);
  REQUIRE(r1.has_value());
  REQUIRE(r2.has_value());

  REQUIRE(r1->quantum == 2);
  REQUIRE(r1->context_switch_overhead == 1);
  REQUIRE(r1->disk_cost == 3);
  REQUIRE(r1->seed == 42);
  REQUIRE(r1->processes.size() == 3);
  REQUIRE(r1->processes[0].name == "P1");
  REQUIRE(r1->processes[0].tape.size() == 5);
  REQUIRE(r1->processes[1].name == "P2");
  REQUIRE(r1->processes[1].tape.size() == 4);
  REQUIRE(r1->processes[2].name == "P3");
  REQUIRE(r1->processes[2].tape.size() == 6);

  // Determinismo garantido pela mesma seed e variação com seed_override distinto
  for (std::size_t i = 0; i < r1->processes[0].tape.size(); ++i) {
    auto a = std::get_if<MemoryRead>(&r1->processes[0].tape[i]);
    auto b = std::get_if<MemoryRead>(&r2->processes[0].tape[i]);
    REQUIRE(a != nullptr);
    REQUIRE(b != nullptr);
    REQUIRE(a->virtual_addr == b->virtual_addr);
  }

  auto r_override = ScenarioParser::from_json_string(pdf_json, 999);
  REQUIRE(r_override.has_value());
  REQUIRE(r_override->seed == 999);
  bool any_diff = false;
  for (std::size_t i = 0; i < r1->processes[0].tape.size(); ++i) {
    auto a = std::get_if<MemoryRead>(&r1->processes[0].tape[i]);
    auto c = std::get_if<MemoryRead>(&r_override->processes[0].tape[i]);
    if (a && c && a->virtual_addr != c->virtual_addr) {
      any_diff = true;
    }
  }
  REQUIRE(any_diff);
}
