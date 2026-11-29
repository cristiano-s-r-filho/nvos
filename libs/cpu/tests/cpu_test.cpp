#include <catch2/catch_test_macros.hpp>

#include "nvos/cpu/fcfs.hpp"
#include "nvos/cpu/round_robin.hpp"
#include "nvos/cpu/sjf.hpp"
#include "nvos/cpu/mlfq.hpp"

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

TEST_CASE("MLFQ Scheduler: despromoção de nível e boost", "[cpu][mlfq]") {
  // 3 níveis: Q0 (q=2), Q1 (q=4), Q2 (q=8), boost a cada 20 ticks
  MlfqScheduler sched({{2}, {4}, {8}}, 20);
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
}
