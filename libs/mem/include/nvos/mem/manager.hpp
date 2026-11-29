#pragma once

#include <expected>
#include <string_view>

#include "nvos/core/ids.hpp"
#include "nvos/core/tick.hpp"
#include "nvos/mem/types.hpp"

namespace nvos::mem {

// Contrato formal do subsistema de memória (conforme docs/designs/subsystems/03_memory_management.md)
class MemoryManager {
 public:
  virtual ~MemoryManager() = default;

  [[nodiscard]] virtual std::string_view name() const noexcept = 0;

  // --- Layer 1: Memória Virtual, TLB & Paginação ---
  virtual std::expected<PhysicalAddress, MemoryFault> translate(core::Pid pid, VirtualAddress virtual_addr, core::Tick now) = 0;
  virtual std::expected<FrameId, MemoryError> handle_page_fault(MemoryFault fault, core::Tick now) = 0;

  // --- Layer 2: Heap Contíguo Físico ---
  virtual std::expected<HeapBlock, MemoryError> allocate_heap(core::Pid pid, std::size_t size_bytes) = 0;
  virtual std::expected<void, MemoryError> free_heap(core::Pid pid, core::HeapBlockId block_id) = 0;

  // --- Métricas e Telemetria ---
  [[nodiscard]] virtual FragmentationReport fragmentation_metrics() const = 0;
  [[nodiscard]] virtual std::size_t tlb_hits() const noexcept = 0;
  [[nodiscard]] virtual std::size_t tlb_misses() const noexcept = 0;
  [[nodiscard]] virtual double tlb_hit_ratio() const noexcept = 0;
  [[nodiscard]] virtual std::size_t page_accesses() const noexcept = 0;
  [[nodiscard]] virtual std::size_t page_hits() const noexcept = 0;
  [[nodiscard]] virtual std::size_t page_faults() const noexcept = 0;
  [[nodiscard]] virtual double page_hit_ratio() const noexcept = 0;
  [[nodiscard]] virtual std::string_view page_replacement_policy_name() const noexcept = 0;
  [[nodiscard]] virtual std::string_view heap_allocator_name() const noexcept = 0;
  [[nodiscard]] virtual const std::vector<MemoryAccessRecord>& access_history() const noexcept = 0;
};

}  // namespace nvos::mem
