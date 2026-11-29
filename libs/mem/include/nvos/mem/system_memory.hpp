#pragma once

#include <map>
#include <memory>

#include "nvos/mem/allocators.hpp"
#include "nvos/mem/manager.hpp"
#include "nvos/mem/page_table.hpp"
#include "nvos/mem/tlb.hpp"

namespace nvos::mem {

// Implementação integrada de gerenciamento de memória do nvos (Layer 1 + Layer 2)
class SystemMemoryManager final : public MemoryManager {
 public:
  struct Config {
    std::size_t           tlb_capacity{8};
    std::size_t           total_frames{64};
    ReplacementPolicyKind replacement_policy{ReplacementPolicyKind::Clock};
    ContiguousHeapAllocator::Strategy heap_strategy{ContiguousHeapAllocator::Strategy::FirstFit};
    std::size_t           heap_capacity{1024 * 1024};
  };

  SystemMemoryManager() : SystemMemoryManager(Config{}) {}
  explicit SystemMemoryManager(Config config)
      : config_(config),
        tlb_(config.tlb_capacity),
        frame_mgr_(config.total_frames, config.replacement_policy),
        heap_allocator_(std::make_unique<ContiguousHeapAllocator>(config.heap_capacity, config.heap_strategy)) {}

  [[nodiscard]] std::string_view name() const noexcept override {
    return "DualLayerMemoryManager";
  }

  std::expected<PhysicalAddress, MemoryFault> translate(core::Pid pid, VirtualAddress virtual_addr, core::Tick now) override;
  std::expected<FrameId, MemoryError> handle_page_fault(MemoryFault fault, core::Tick now) override;

  std::expected<HeapBlock, MemoryError> allocate_heap(core::Pid pid, std::size_t size_bytes) override;
  std::expected<void, MemoryError> free_heap(core::Pid pid, core::HeapBlockId block_id) override;

  [[nodiscard]] FragmentationReport fragmentation_metrics() const override {
    return heap_allocator_->fragmentation();
  }

  [[nodiscard]] std::size_t tlb_hits() const noexcept override { return tlb_.hits(); }
  [[nodiscard]] std::size_t tlb_misses() const noexcept override { return tlb_.misses(); }
  [[nodiscard]] double tlb_hit_ratio() const noexcept override { return tlb_.hit_ratio(); }
  [[nodiscard]] std::size_t page_accesses() const noexcept override { return page_accesses_count_; }
  [[nodiscard]] std::size_t page_hits() const noexcept override { return page_hits_count_; }
  [[nodiscard]] std::size_t page_faults() const noexcept override { return page_faults_count_; }
  [[nodiscard]] double page_hit_ratio() const noexcept override {
    return page_accesses_count_ > 0
               ? static_cast<double>(page_hits_count_) / static_cast<double>(page_accesses_count_)
               : 0.0;
  }
  [[nodiscard]] std::string_view page_replacement_policy_name() const noexcept override {
    switch (config_.replacement_policy) {
      case ReplacementPolicyKind::Fifo:  return "FIFO";
      case ReplacementPolicyKind::Lru:   return "LRU";
      case ReplacementPolicyKind::Clock: return "Clock (Second-Chance)";
    }
    return "Unknown";
  }
  [[nodiscard]] std::string_view heap_allocator_name() const noexcept override {
    return heap_allocator_->name();
  }
  [[nodiscard]] const std::vector<MemoryAccessRecord>& access_history() const noexcept override {
    return access_history_;
  }
  [[nodiscard]] const FrameManager& frame_manager() const noexcept { return frame_mgr_; }

  void on_process_terminated(core::Pid pid);

 private:
  PageDirectory& get_or_create_page_dir(core::Pid pid);

  Config                               config_;
  SoftwareTlb                          tlb_;
  FrameManager                         frame_mgr_;
  std::unique_ptr<HeapAllocator>       heap_allocator_;
  std::map<core::Pid, PageDirectory>   page_directories_;
  std::size_t                          page_accesses_count_{0};
  std::size_t                          page_hits_count_{0};
  std::size_t                          page_faults_count_{0};
  std::vector<MemoryAccessRecord>      access_history_;
};

}  // namespace nvos::mem
