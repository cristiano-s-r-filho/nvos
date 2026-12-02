#include <catch2/catch_test_macros.hpp>

#include "nvos/cpu/autoral.hpp"
#include "nvos/cpu/cfs.hpp"
#include "nvos/cpu/edf.hpp"
#include "nvos/cpu/fcfs.hpp"
#include "nvos/cpu/priority.hpp"
#include "nvos/cpu/round_robin.hpp"
#include "nvos/cpu/sjf.hpp"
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
  REQUIRE(m.process_metrics.size() == 2);
}

TEST_CASE("Kernel: Intercalação de sono (Sleep) e cálculo correto de tempo de espera", "[kernel][sleep]") {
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
  // Tempo bloqueado em Sleep não deve inflar o waiting_time de P1
  REQUIRE(m.process_metrics.size() == 2);
  for (const auto& pm : m.process_metrics) {
    REQUIRE(pm.waiting_time <= pm.turnaround_time);
    REQUIRE(pm.completion_tick.has_value());
    REQUIRE_FALSE(pm.start_ticks.empty());
  }
}

TEST_CASE("Kernel: Sobrecarga de troca de contexto (context_switch_overhead)", "[kernel][overhead]") {
  auto sched = std::make_unique<RoundRobinScheduler>(2);
  auto mem = std::make_unique<SystemMemoryManager>();
  KernelConfig cfg;
  cfg.context_switch_overhead = 1;  // 1 tick de sobrecarga a cada troca de contexto

  Kernel kern(std::move(sched), std::move(mem), nullptr, nullptr, cfg);

  kern.spawn_process("P1", Tick{0}, PriorityLevel{0}, {Cpu{4}});
  kern.spawn_process("P2", Tick{0}, PriorityLevel{0}, {Cpu{2}});

  auto r = kern.run_until(Tick{50});
  REQUIRE(r.has_value());
  REQUIRE_FALSE(kern.is_running());

  auto m = kern.compute_metrics();
  REQUIRE(m.processes_completed == 2);
  // Ticks úteis de CPU continuam sendo 4 + 2 = 6 (excluindo overhead)
  REQUIRE(m.cpu_busy_ticks == 6);
  // Deve ter ocorrido pelo menos 2 trocas de contexto (P1->P2 e P2->P1)
  REQUIRE(m.context_switches >= 2);
  REQUIRE(m.total_ticks > m.cpu_busy_ticks);
}

TEST_CASE("Kernel: Rastreamento de deadlines (cumprido vs violado)", "[kernel][deadline]") {
  auto sched = std::make_unique<EdfScheduler>();
  auto mem = std::make_unique<SystemMemoryManager>();
  Kernel kern(std::move(sched), std::move(mem));

  // P1 chega em 0, precisa de 3 ticks, deadline 4 -> deve cumprir
  kern.spawn_process("P_OK", Tick{0}, PriorityLevel{1}, {Cpu{3}}, Tick{4});
  // P2 chega em 0, precisa de 5 ticks, deadline 6 -> começa em 3, termina em 8 -> estoura deadline
  kern.spawn_process("P_MISS", Tick{0}, PriorityLevel{1}, {Cpu{5}}, Tick{6});

  auto r = kern.run_until(Tick{50});
  REQUIRE(r.has_value());
  REQUIRE_FALSE(kern.is_running());

  auto m = kern.compute_metrics();
  REQUIRE(m.processes_completed == 2);
  REQUIRE(m.deadlines_missed == 1);
  REQUIRE(m.process_metrics.size() == 2);
  REQUIRE(m.process_metrics[0].deadline_ok == true);
  REQUIRE(m.process_metrics[1].deadline_ok == false);
}

TEST_CASE("Kernel: Caso Base do PDF — validação exata de FCFS, SJF, RR, Priority e EDF", "[kernel][pdf]") {
  auto make_gantt = [](const Kernel& k) {
    std::string g;
    for (const auto& s : k.history()) {
      if (s.is_context_switch) g.push_back('X');
      else if (s.running_pid.has_value()) g.push_back(static_cast<char>('0' + s.running_pid->value));
      else g.push_back('.');
    }
    return g;
  };

  auto run_base = [&](std::unique_ptr<Scheduler> sched) {
    KernelConfig cfg;
    cfg.context_switch_overhead = 1;
    Kernel k(std::move(sched), std::make_unique<SystemMemoryManager>(), nullptr, nullptr, cfg);
    k.spawn_process("P1", Tick{0}, PriorityLevel{2}, {Cpu{5}}, Tick{8});
    k.spawn_process("P2", Tick{1}, PriorityLevel{1}, {Cpu{4}}, Tick{12});
    k.spawn_process("P3", Tick{3}, PriorityLevel{3}, {Cpu{2}}, Tick{20});
    REQUIRE(k.run_until(Tick{100}).has_value());
    REQUIRE_FALSE(k.is_running());
    return std::pair{k.compute_metrics(), make_gantt(k)};
  };

  SECTION("FCFS") {
    auto [m, gantt] = run_base(std::make_unique<FcfsScheduler>());
    REQUIRE(gantt == "11111X2222X33");
    REQUIRE(m.total_ticks == 13);
    REQUIRE(m.cpu_busy_ticks == 11);
    REQUIRE(m.context_switches == 2);
    REQUIRE(m.deadlines_missed == 0);
    REQUIRE(m.process_metrics[0].completion_tick == 5);
    REQUIRE(m.process_metrics[1].completion_tick == 10);
    REQUIRE(m.process_metrics[2].completion_tick == 13);
  }

  SECTION("SJF (nao preemptivo)") {
    auto [m, gantt] = run_base(std::make_unique<SjfScheduler>(false));
    REQUIRE(gantt == "11111X33X2222");
    REQUIRE(m.total_ticks == 13);
    REQUIRE(m.deadlines_missed == 1);  // P2 termina em 13 > 12
    REQUIRE(m.process_metrics[1].deadline_ok == false);
  }

  SECTION("RoundRobin (quantum=2)") {
    auto [m, gantt] = run_base(std::make_unique<RoundRobinScheduler>(2));
    REQUIRE(gantt == "11X22X11X33X22X1");
    REQUIRE(m.total_ticks == 16);
    REQUIRE(m.context_switches == 5);
    REQUIRE(m.deadlines_missed == 2);  // P1(16>8) e P2(14>12)
  }

  SECTION("Priority (preemptivo)") {
    auto [m, gantt] = run_base(std::make_unique<PriorityScheduler>());
    REQUIRE(gantt == "1X2222X1111X33");
    REQUIRE(m.total_ticks == 14);
    REQUIRE(m.preemptions == 1);
    REQUIRE(m.context_switches == 3);
    REQUIRE(m.deadlines_missed == 1);  // P1(11>8)
  }

  SECTION("EDF (preemptivo)") {
    auto [m, gantt] = run_base(std::make_unique<EdfScheduler>());
    REQUIRE(gantt == "11111X2222X33");
    REQUIRE(m.total_ticks == 13);
    REQUIRE(m.deadlines_missed == 0);
  }
}
