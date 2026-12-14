#include <catch2/catch_test_macros.hpp>
#include <random>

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

TEST_CASE("Kernel: Caso Base do PDF — validação exata dos 7 algoritmos obrigatórios", "[kernel][pdf]") {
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

  SECTION("CFS-Sim (vruntime ponderado por prioridade)") {
    auto [m, gantt] = run_base(std::make_unique<CfsScheduler>());
    REQUIRE(gantt == "1X2X1X2X1X2X3X1X2X3X1");
    REQUIRE(m.total_ticks == 21);
    REQUIRE(m.cpu_busy_ticks == 11);
    REQUIRE(m.context_switches == 10);
    REQUIRE(m.preemptions == 8);
    REQUIRE(m.deadlines_missed == 2);
  }

  SECTION("Autoral (ADAPT-OS com histerese adaptativa)") {
    auto [m, gantt] = run_base(std::make_unique<AutoralScheduler>());
    REQUIRE(gantt == "11111X2222X33");
    REQUIRE(m.total_ticks == 13);
    REQUIRE(m.cpu_busy_ticks == 11);
    REQUIRE(m.context_switches == 2);
    REQUIRE(m.preemptions == 0);
    REQUIRE(m.deadlines_missed == 0);
  }
}

TEST_CASE("Kernel: Round-Robin — chegada na fronteira exata de expiração de quantum", "[kernel][rr][edge]") {
  Kernel k(std::make_unique<RoundRobinScheduler>(2), std::make_unique<SystemMemoryManager>());
  k.spawn_process("P1", Tick{0}, PriorityLevel{1}, {Cpu{4}}, Tick{10});
  k.spawn_process("P2", Tick{2}, PriorityLevel{1}, {Cpu{2}}, Tick{10});

  REQUIRE(k.run_until(Tick{50}).has_value());
  REQUIRE_FALSE(k.is_running());

  std::string gantt;
  for (const auto& s : k.history()) {
    if (s.is_context_switch) gantt.push_back('X');
    else if (s.running_pid.has_value()) gantt.push_back(static_cast<char>('0' + s.running_pid->value));
    else gantt.push_back('.');
  }

  auto m = k.compute_metrics();
  REQUIRE(gantt == "112211");
  REQUIRE(m.preemptions == 1);
  REQUIRE(m.context_switches == 2);
}

TEST_CASE("Kernel: Caso com Ociosidade do PDF — sem falsas preempções com fila vazia", "[kernel][idle][pdf]") {
  KernelConfig cfg;
  cfg.context_switch_overhead = 1;
  Kernel k(std::make_unique<RoundRobinScheduler>(2), std::make_unique<SystemMemoryManager>(), nullptr, nullptr, cfg);

  k.spawn_process("P1", Tick{0},  PriorityLevel{2}, {Cpu{3}}, Tick{6});
  k.spawn_process("P2", Tick{7},  PriorityLevel{1}, {Cpu{4}}, Tick{13});
  k.spawn_process("P3", Tick{15}, PriorityLevel{3}, {Cpu{3}}, Tick{20});

  REQUIRE(k.run_until(Tick{100}).has_value());
  REQUIRE_FALSE(k.is_running());

  std::string gantt;
  for (const auto& s : k.history()) {
    if (s.is_context_switch) gantt.push_back('X');
    else if (s.running_pid.has_value()) gantt.push_back(static_cast<char>('0' + s.running_pid->value));
    else gantt.push_back('.');
  }

  auto m = k.compute_metrics();
  REQUIRE(gantt == "111....2222....333");
  REQUIRE(m.total_ticks == 18);
  REQUIRE(m.cpu_busy_ticks == 10);
  REQUIRE(m.cpu_idle_ticks == 8);
  REQUIRE(m.preemptions == 0);
  REQUIRE(m.context_switches == 0);
  for (const auto& pm : m.process_metrics) {
    REQUIRE(pm.start_ticks.size() == 1);
    REQUIRE(pm.waiting_time == 0);
    REQUIRE(pm.blocked_ticks == 0);
  }
}

TEST_CASE("Kernel: Caso com Memória Virtual do PDF — determinismo por seed, page faults e sobrecarga após bloqueio", "[kernel][vm][pdf]") {
  auto run_vm_with_seed = [](std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    auto make_vm_tape = [&](std::uint32_t exec_ticks, std::uint32_t num_pages) {
      std::vector<InstructionToken> tape;
      for (std::uint32_t step = 0; step < exec_ticks; ++step) {
        std::uint32_t vpn = static_cast<std::uint32_t>(rng() % num_pages);
        tape.push_back(MemoryRead{vpn * 4096u});
      }
      return tape;
    };

    SystemMemoryManager::Config mem_cfg;
    mem_cfg.total_frames = 6;
    mem_cfg.tlb_capacity = 4;
    mem_cfg.replacement_policy = ReplacementPolicyKind::Clock;

    KernelConfig kcfg;
    kcfg.context_switch_overhead = 1;
    kcfg.disk_cost = 3;
    kcfg.seed = seed;

    Kernel k(std::make_unique<FcfsScheduler>(),
             std::make_unique<SystemMemoryManager>(mem_cfg),
             nullptr,
             nullptr,
             kcfg);

    k.spawn_process("P1", Tick{0}, PriorityLevel{2}, make_vm_tape(5, 6), Tick{8},  6);
    k.spawn_process("P2", Tick{1}, PriorityLevel{1}, make_vm_tape(4, 4), Tick{12}, 4);
    k.spawn_process("P3", Tick{3}, PriorityLevel{3}, make_vm_tape(6, 3), Tick{14}, 3);

    REQUIRE(k.run_until(Tick{200}).has_value());
    REQUIRE_FALSE(k.is_running());

    std::string gantt;
    for (const auto& s : k.history()) {
      if (s.is_context_switch) gantt.push_back('X');
      else if (s.running_pid.has_value()) gantt.push_back(static_cast<char>('0' + s.running_pid->value));
      else gantt.push_back('.');
    }
    return std::pair{k.compute_metrics(), gantt};
  };

  auto [m1, g1] = run_vm_with_seed(42);
  auto [m2, g2] = run_vm_with_seed(42);

  // Reprodutibilidade determinística estrita para a mesma seed
  REQUIRE(g1 == g2);
  REQUIRE(m1.total_page_faults == m2.total_page_faults);
  REQUIRE(m1.tlb_hits == m2.tlb_hits);

  // Em t=0 P1 sofre Page Fault ('.') e em t=1 a troca P1->P2 exige sobrecarga de contexto ('X')
  REQUIRE(g1 == ".X.X.X1.X222.X33.X1.X2X3333X1...1...1");
  REQUIRE(m1.processes_completed == 3);
  REQUIRE(m1.cpu_busy_ticks == 15);
  REQUIRE(m1.total_page_faults == 9);
  REQUIRE(m1.context_switches == 9);

  for (const auto& pm : m1.process_metrics) {
    REQUIRE(pm.blocked_ticks > 0);
    REQUIRE(pm.turnaround_time == pm.execution_time + pm.waiting_time + pm.blocked_ticks);
  }
}
