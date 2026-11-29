#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <list>
#include <map>
#include <vector>

#include "nvos/core/ids.hpp"
#include "nvos/mem/types.hpp"

namespace nvos::mem {

// Interface para alocadores contíguos de heap físico (Layer 2)
class HeapAllocator {
 public:
  virtual ~HeapAllocator() = default;
  [[nodiscard]] virtual std::string_view name() const noexcept = 0;

  virtual std::expected<HeapBlock, MemoryError> allocate(core::Pid pid, std::size_t size) = 0;
  virtual std::expected<void, MemoryError> free(core::Pid pid, core::HeapBlockId id) = 0;
  [[nodiscard]] virtual FragmentationReport fragmentation() const noexcept = 0;
};

// First-Fit / Best-Fit Allocator
class ContiguousHeapAllocator final : public HeapAllocator {
 public:
  enum class Strategy { FirstFit, BestFit };

  explicit ContiguousHeapAllocator(std::size_t total_capacity_bytes = 1024 * 1024,
                                   Strategy strategy = Strategy::FirstFit,
                                   std::uint32_t base_physical_offset = 0x10000000)
      : total_capacity_(total_capacity_bytes), strategy_(strategy), base_offset_(base_physical_offset) {
    free_list_.push_back(BlockRecord{base_offset_, total_capacity_bytes, false, core::Pid{0}, core::HeapBlockId{0}});
  }

  [[nodiscard]] std::string_view name() const noexcept override {
    return strategy_ == Strategy::FirstFit ? "First-Fit" : "Best-Fit";
  }

  std::expected<HeapBlock, MemoryError> allocate(core::Pid pid, std::size_t size) override;
  std::expected<void, MemoryError> free(core::Pid pid, core::HeapBlockId id) override;
  [[nodiscard]] FragmentationReport fragmentation() const noexcept override;

 private:
  struct BlockRecord {
    std::uint32_t     address;
    std::size_t       size;
    bool              allocated;
    core::Pid         owner;
    core::HeapBlockId block_id;
  };

  void coalesce();

  std::size_t                total_capacity_;
  Strategy                   strategy_;
  std::uint32_t              base_offset_;
  std::uint32_t              next_block_id_{1};
  std::list<BlockRecord>     free_list_;
  std::map<core::HeapBlockId, std::list<BlockRecord>::iterator> active_blocks_;
};

// Binary Buddy Allocator (particiona blocos em potências de 2, merges recursivos)
class BuddyAllocator final : public HeapAllocator {
 public:
  explicit BuddyAllocator(std::size_t total_capacity_bytes = 1024 * 1024,
                          std::uint32_t base_physical_offset = 0x20000000);

  [[nodiscard]] std::string_view name() const noexcept override { return "Buddy-Allocator"; }

  std::expected<HeapBlock, MemoryError> allocate(core::Pid pid, std::size_t size) override;
  std::expected<void, MemoryError> free(core::Pid pid, core::HeapBlockId id) override;
  [[nodiscard]] FragmentationReport fragmentation() const noexcept override;

 private:
  struct BuddyNode {
    std::uint32_t     address;
    std::size_t       size;
    bool              allocated{false};
    bool              split{false};
    core::Pid         owner{0};
    core::HeapBlockId block_id{0};
  };

  std::size_t                total_capacity_;
  std::uint32_t              base_offset_;
  std::uint32_t              next_block_id_{1};
  std::vector<BuddyNode>     nodes_;
  std::map<core::HeapBlockId, std::size_t> allocated_nodes_;
};

}  // namespace nvos::mem
