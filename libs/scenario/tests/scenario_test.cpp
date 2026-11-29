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
max_ticks = 200

[[process]]
name = "p_cpu"
arrival = 0
priority = 0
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
  REQUIRE(cfg.max_ticks == Tick{200});

  REQUIRE(cfg.processes.size() == 2);
  REQUIRE(cfg.processes[0].name == "p_cpu");
  REQUIRE(cfg.processes[0].tape.size() == 4);

  REQUIRE(cfg.processes[1].name == "p_io");
  REQUIRE(cfg.processes[1].tape.size() == 3);
}
