#include <catch2/catch_test_macros.hpp>

#include "nvos/cpu/round_robin.hpp"
#include "nvos/kernel/kernel.hpp"
#include "nvos/mem/system_memory.hpp"

using namespace nvos::core;
using namespace nvos::cpu;
using namespace nvos::mem;
using namespace nvos::kernel;

TEST_CASE("Kernel: Execução completa determinística com Two-Phase Commit", "[kernel]") {
  auto sched = std::make_unique<RoundRobinScheduler>(2);
  auto mem = std::make_unique<SystemMemoryManager>();
  Kernel kern(std::move(sched), std::move(mem));

  // Processo 1: 3 ticks de CPU
  kern.spawn_process("P1", Tick{0}, PriorityLevel{0}, {Cpu{3}});
  // Processo 2: 2 ticks de CPU
  kern.spawn_process("P2", Tick{0}, PriorityLevel{0}, {Cpu{2}});

  // Roda até completion
  auto r = kern.run_until(Tick{50});
  REQUIRE(r.has_value());

  // Ambos devem ter terminado
  REQUIRE_FALSE(kern.is_running());

  auto m = kern.compute_metrics();
  REQUIRE(m.processes_completed == 2);
  REQUIRE(m.cpu_busy_ticks == 5);
}

TEST_CASE("Kernel: Intercalação de sono (Sleep) e preempção", "[kernel][sleep]") {
  auto sched = std::make_unique<RoundRobinScheduler>(4);
  auto mem = std::make_unique<SystemMemoryManager>();
  Kernel kern(std::move(sched), std::move(mem));

  // P1: Cpu(2), Sleep(5), Cpu(2)
  kern.spawn_process("P1", Tick{0}, PriorityLevel{0}, {Cpu{2}, Sleep{5}, Cpu{2}});
  // P2: Cpu(4)
  kern.spawn_process("P2", Tick{1}, PriorityLevel{0}, {Cpu{4}});

  auto r = kern.run_until(Tick{100});
  REQUIRE(r.has_value());
  REQUIRE_FALSE(kern.is_running());

  auto m = kern.compute_metrics();
  REQUIRE(m.processes_completed == 2);
  REQUIRE(m.cpu_busy_ticks == 8);
}
