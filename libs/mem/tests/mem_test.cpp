#include <catch2/catch_test_macros.hpp>

#include "nvos/mem/allocators.hpp"
#include "nvos/mem/system_memory.hpp"

using namespace nvos::core;
using namespace nvos::mem;

TEST_CASE("Heap Allocator: First-Fit alocação contígua e coalescência", "[mem][heap]") {
  ContiguousHeapAllocator alloc(1024 * 1024, ContiguousHeapAllocator::Strategy::FirstFit);
  Pid p1{1};

  auto b1 = alloc.allocate(p1, 1024);
  REQUIRE(b1.has_value());
  REQUIRE(b1->size_bytes >= 1024);

  auto b2 = alloc.allocate(p1, 2048);
  REQUIRE(b2.has_value());

  // Não podem sobrepor-se
  REQUIRE_FALSE(b1->overlaps(*b2));

  // Liberta b1
  REQUIRE(alloc.free(p1, b1->id).has_value());

  // Alocação de 512 deve reutilizar o slot livre de b1
  auto b3 = alloc.allocate(p1, 512);
  REQUIRE(b3.has_value());
  REQUIRE(b3->base_addr == b1->base_addr);

  // Liberta b3 e b2 -> coalescência
  REQUIRE(alloc.free(p1, b3->id).has_value());
  REQUIRE(alloc.free(p1, b2->id).has_value());

  auto frag = alloc.fragmentation();
  REQUIRE(frag.allocated_bytes == 0);
  REQUIRE(frag.free_bytes == 1024 * 1024);
}

TEST_CASE("Buddy Allocator: alocação e potências de 2", "[mem][buddy]") {
  BuddyAllocator buddy(64 * 1024);
  Pid p1{1};

  auto b1 = buddy.allocate(p1, 100);
  REQUIRE(b1.has_value());

  auto b2 = buddy.allocate(p1, 500);
  REQUIRE(b2.has_value());

  REQUIRE_FALSE(b1->overlaps(*b2));

  REQUIRE(buddy.free(p1, b1->id).has_value());
  REQUIRE(buddy.free(p1, b2->id).has_value());
}

TEST_CASE("SystemMemoryManager: TLB, Page Fault e Paginação Hierárquica", "[mem][system]") {
  SystemMemoryManager::Config cfg;
  cfg.tlb_capacity = 4;
  cfg.total_frames = 8;
  cfg.replacement_policy = ReplacementPolicyKind::Clock;

  SystemMemoryManager mm(cfg);
  Pid p1{1};
  VirtualAddress vaddr{0x00401020};  // VPN = 0x401, offset = 0x20

  // 1. Primeira tradução: tabela vazia -> Page Fault
  auto r1 = mm.translate(p1, vaddr, Tick{1});
  REQUIRE_FALSE(r1.has_value());
  REQUIRE(std::holds_alternative<PageFault>(r1.error()));

  // 2. Resolve Page Fault
  auto frame = mm.handle_page_fault(r1.error(), Tick{1});
  REQUIRE(frame.has_value());

  // 3. Segunda tradução: deve dar TLB hit!
  auto r2 = mm.translate(p1, vaddr, Tick{2});
  REQUIRE(r2.has_value());
  REQUIRE(r2->offset() == 0x20);
  REQUIRE(mm.tlb_hits() == 1);
}
