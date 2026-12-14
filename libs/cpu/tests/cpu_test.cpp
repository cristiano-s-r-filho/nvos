#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "nvos/cpu/autoral.hpp"
#include "nvos/cpu/cfs.hpp"
#include "nvos/cpu/edf.hpp"
#include "nvos/cpu/fcfs.hpp"
#include "nvos/cpu/mlfq.hpp"
#include "nvos/cpu/priority.hpp"
#include "nvos/cpu/round_robin.hpp"
#include "nvos/cpu/sjf.hpp"

using namespace nvos::core;
using namespace nvos::cpu;

TEST_CASE("FCFS Scheduler: ordem FIFO estrita", "[cpu][fcfs]") {
  FcfsScheduler sched;
  Pid p1{1}, p2{2}, p3{3};

  REQUIRE(sched.add_process(p1, PriorityLevel{0}).has_value());
  REQUIRE(sched.add_process(p2, PriorityLevel{0}).has_value());
  REQUIRE(sched.add_process(p3, PriorityLevel{0}).has_value());

  // Duplicados devem falhar
  REQUIRE_FALSE(sched.add_process(p1, PriorityLevel{0}).has_value());

  auto next1 = sched.schedule_next(Tick{0});
  REQUIRE(next1.has_value());
  REQUIRE(next1.value() == p1);

  // FCFS não faz preempção no tick
  auto act = sched.tick(p1);
  REQUIRE(act.has_value());
  REQUIRE(*act == SchedulingAction::Continue);

  auto next2 = sched.schedule_next(Tick{1});
  REQUIRE(next2.has_value());
  REQUIRE(next2.value() == p2);

  auto next3 = sched.schedule_next(Tick{2});
  REQUIRE(next3.has_value());
  REQUIRE(next3.value() == p3);

  auto empty = sched.schedule_next(Tick{3});
  REQUIRE(empty.has_value());
  REQUIRE_FALSE(empty.value().has_value());
}

TEST_CASE("Round Robin Scheduler: preempção após esgotamento de quantum", "[cpu][rr]") {
  RoundRobinScheduler sched(3);  // quantum = 3 ticks
  Pid p1{1}, p2{2};

  REQUIRE(sched.add_process(p1, PriorityLevel{0}).has_value());
  REQUIRE(sched.add_process(p2, PriorityLevel{0}).has_value());

  auto next = sched.schedule_next(Tick{0});
  REQUIRE(next.value() == p1);

  // Tick 1
  auto a1 = sched.tick(p1);
  REQUIRE(*a1 == SchedulingAction::Continue);

  // Tick 2
  auto a2 = sched.tick(p1);
  REQUIRE(*a2 == SchedulingAction::Continue);

  // Tick 3: quantum expirou! Preempção!
  auto a3 = sched.tick(p1);
  REQUIRE(*a3 == SchedulingAction::Preempt);

  // Reinsere p1 e escalona próximo
  REQUIRE(sched.add_process(p1, PriorityLevel{0}).has_value());
  auto next2 = sched.schedule_next(Tick{3});
  REQUIRE(next2.value() == p2);
}

TEST_CASE("MLFQ Scheduler: despromoção de nível e boost em idle", "[cpu][mlfq]") {
  // 3 níveis: Q0 (q=2), Q1 (q=4), Q2 (q=8), boost a cada 5 ticks
  MlfqScheduler sched({{2}, {4}, {8}}, 5);
  Pid p1{10};

  REQUIRE(sched.add_process(p1, PriorityLevel{0}).has_value());
  REQUIRE(sched.process_level(p1) == 0);

  auto n = sched.schedule_next(Tick{0});
  REQUIRE(n.value() == p1);

  // Tick 1 em Q0
  REQUIRE(*sched.tick(p1) == SchedulingAction::Continue);
  REQUIRE(sched.process_level(p1) == 0);

  // Tick 2 em Q0 -> esgota quantum de Q0 (2), despromovido para Q1!
  REQUIRE(*sched.tick(p1) == SchedulingAction::Preempt);
  REQUIRE(sched.process_level(p1) == 1);

  // Reinsere p1 (em Q1) e avança 3 idle ticks para disparar boost (2 + 3 = 5)
  REQUIRE(sched.add_process(p1, PriorityLevel{0}).has_value());
  sched.on_idle_tick();
  sched.on_idle_tick();
  sched.on_idle_tick();
  REQUIRE(sched.process_level(p1) == 0);
}

TEST_CASE("SJF / SRTF Scheduler: metadados de burst e preempção SRTF", "[cpu][sjf]") {
  SjfScheduler sched(true);  // SRTF (preemptivo)
  Pid p1{1}, p2{2};

  sched.notify_process_metadata(p1, 10, std::nullopt, PriorityLevel{1});
  REQUIRE(sched.add_process(p1, PriorityLevel{1}).has_value());
  REQUIRE(sched.schedule_next(Tick{0}).value() == p1);

  // Consome 1 tick -> p1 fica com 9 restantes
  sched.on_cpu_tick_consumed(p1);
  REQUIRE(*sched.tick(p1) == SchedulingAction::Continue);

  // Chega p2 com burst 3 (< 9) -> deve preemptar p1
  sched.notify_process_metadata(p2, 3, std::nullopt, PriorityLevel{1});
  REQUIRE(sched.add_process(p2, PriorityLevel{1}).has_value());
  REQUIRE(*sched.tick(p1) == SchedulingAction::Preempt);

  REQUIRE(sched.add_process(p1, PriorityLevel{1}).has_value());
  REQUIRE(sched.schedule_next(Tick{1}).value() == p2);
}

TEST_CASE("Priority Scheduler: seleção por maior prioridade e preempção", "[cpu][priority]") {
  PriorityScheduler sched;
  Pid p1{1}, p2{2}, p3{3};

  // Menor valor numérico = maior prioridade
  REQUIRE(sched.add_process(p1, PriorityLevel{3}).has_value());
  REQUIRE(sched.add_process(p2, PriorityLevel{1}).has_value());

  // p2 (prio 1) deve ser escolhido antes de p1 (prio 3)
  auto n1 = sched.schedule_next(Tick{0});
  REQUIRE(n1.has_value());
  REQUIRE(n1.value() == p2);
  REQUIRE(*sched.tick(p2) == SchedulingAction::Continue);

  // Chega p3 com prioridade 0 (mais alta que p2) -> preempção!
  REQUIRE(sched.add_process(p3, PriorityLevel{0}).has_value());
  REQUIRE(*sched.tick(p2) == SchedulingAction::Preempt);

  REQUIRE(sched.add_process(p2, PriorityLevel{1}).has_value());
  REQUIRE(sched.schedule_next(Tick{1}).value() == p3);
}

TEST_CASE("EDF Scheduler: menor deadline absoluto e preempção", "[cpu][edf]") {
  EdfScheduler sched;
  Pid p1{1}, p2{2}, p3{3};

  sched.notify_process_metadata(p1, 5, Tick{20}, PriorityLevel{1});
  sched.notify_process_metadata(p2, 4, Tick{12}, PriorityLevel{1});
  REQUIRE(sched.add_process(p1, PriorityLevel{1}).has_value());
  REQUIRE(sched.add_process(p2, PriorityLevel{1}).has_value());

  // p2 (deadline 12) vence p1 (deadline 20)
  REQUIRE(sched.schedule_next(Tick{0}).value() == p2);
  REQUIRE(*sched.tick(p2) == SchedulingAction::Continue);

  // Chega p3 com deadline 8 (< 12) -> preempção!
  sched.notify_process_metadata(p3, 2, Tick{8}, PriorityLevel{1});
  REQUIRE(sched.add_process(p3, PriorityLevel{1}).has_value());
  REQUIRE(*sched.tick(p2) == SchedulingAction::Preempt);

  REQUIRE(sched.add_process(p2, PriorityLevel{1}).has_value());
  REQUIRE(sched.schedule_next(Tick{1}).value() == p3);
}

TEST_CASE("CFS-Sim Scheduler: vruntime ponderado por prioridade e justiça", "[cpu][cfs]") {
  CfsScheduler sched;
  Pid p1{1}, p2{2};

  REQUIRE(CfsScheduler::weight_for(PriorityLevel{1}) == Catch::Approx(1.0));
  REQUIRE(CfsScheduler::weight_for(PriorityLevel{2}) == Catch::Approx(1.25));
  REQUIRE(CfsScheduler::weight_for(PriorityLevel{3}) == Catch::Approx(1.5625));

  sched.on_tick_begin(Tick{0});
  sched.notify_process_metadata(p1, 5, std::nullopt, PriorityLevel{1});
  sched.notify_process_metadata(p2, 5, std::nullopt, PriorityLevel{2});
  REQUIRE(sched.add_process(p1, PriorityLevel{1}).has_value());
  REQUIRE(sched.add_process(p2, PriorityLevel{2}).has_value());

  // Empate inicial (vruntime 0.0) -> menor PID (p1)
  REQUIRE(sched.schedule_next(Tick{0}).value() == p1);

  // p1 consome 1 tick -> vruntime(p1) = 1.0 > vruntime(p2) = 0.0 -> preempção!
  sched.on_cpu_tick_consumed(p1);
  REQUIRE(sched.vruntime_of(p1) == Catch::Approx(1.0));
  REQUIRE(*sched.tick(p1) == SchedulingAction::Preempt);

  REQUIRE(sched.add_process(p1, PriorityLevel{1}).has_value());
  REQUIRE(sched.schedule_next(Tick{1}).value() == p2);

  // p2 consome 1 tick -> vruntime(p2) = 1.25 > vruntime(p1) = 1.0 -> preempção de volta para p1!
  sched.on_cpu_tick_consumed(p2);
  REQUIRE(sched.vruntime_of(p2) == Catch::Approx(1.25));
  REQUIRE(*sched.tick(p2) == SchedulingAction::Preempt);
}

TEST_CASE("Autoral (ADAPT-OS) Scheduler: prioriza urgência de deadline e aplica histerese adaptativa", "[cpu][autoral]") {
  AutoralScheduler sched;
  Pid p_long{1}, p_urgent{2};

  REQUIRE(sched.preemption_hysteresis() == Catch::Approx(2.0));
  sched.set_context_switch_overhead(2);
  REQUIRE(sched.preemption_hysteresis() == Catch::Approx(9.0));
  sched.set_context_switch_overhead(0);

  sched.on_tick_begin(Tick{0});
  sched.notify_process_metadata(p_long, 10, Tick{100}, PriorityLevel{2});
  sched.notify_process_metadata(p_urgent, 3, Tick{5}, PriorityLevel{1});

  REQUIRE(sched.add_process(p_long, PriorityLevel{2}).has_value());
  REQUIRE(sched.add_process(p_urgent, PriorityLevel{1}).has_value());

  // p_urgent tem folga apertada e menor burst -> deve ser escolhido primeiro
  REQUIRE(sched.schedule_next(Tick{0}).value() == p_urgent);
  REQUIRE(*sched.tick(p_urgent) == SchedulingAction::Continue);
}
