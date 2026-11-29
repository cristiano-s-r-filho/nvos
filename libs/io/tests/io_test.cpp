#include <catch2/catch_test_macros.hpp>

#include "nvos/io/disk_controller.hpp"

using namespace nvos::io;
using namespace nvos::core;

TEST_CASE("VirtualDiskController: cálculo de latência DMA e polling de interrupções", "[io][disk]") {
  VirtualDiskController disk;
  Pid p1{1};

  // Setores 100..102 (cilindro 3). Seek = 3, transfer = 3*2=6, rot = 3 -> total 12 ticks
  Tick finish = disk.schedule_transfer(p1, {100, 101, 102}, Tick{0});
  REQUIRE(finish == Tick{12});
  REQUIRE(disk.pending_transfers_count() == 1);

  // Antes de terminar
  auto done_early = disk.poll_completions(Tick{5});
  REQUIRE(done_early.empty());
  REQUIRE(disk.pending_transfers_count() == 1);

  // Ao atingir completion tick
  auto done = disk.poll_completions(Tick{12});
  REQUIRE(done.size() == 1);
  REQUIRE(done[0] == p1);
  REQUIRE(disk.pending_transfers_count() == 0);
}
