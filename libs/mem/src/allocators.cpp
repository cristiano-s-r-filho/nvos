#include "nvos/mem/allocators.hpp"

#include <bit>
#include <limits>

namespace nvos::mem {

// --- ContiguousHeapAllocator ---

void ContiguousHeapAllocator::coalesce() {
  if (free_list_.empty()) return;
  auto it = free_list_.begin();
  while (it != free_list_.end()) {
    auto next = std::next(it);
    if (next != free_list_.end() && !it->allocated && !next->allocated &&
        it->address + it->size == next->address) {
      it->size += next->size;
      free_list_.erase(next);
    } else {
      ++it;
    }
  }
}

std::expected<HeapBlock, MemoryError> ContiguousHeapAllocator::allocate(core::Pid pid, std::size_t size) {
  if (size == 0) size = 1;
  // Alinhamento a 8 bytes
  size = (size + 7) & ~static_cast<std::size_t>(7);

  auto chosen = free_list_.end();

  if (strategy_ == Strategy::FirstFit) {
    for (auto it = free_list_.begin(); it != free_list_.end(); ++it) {
      if (!it->allocated && it->size >= size) {
        chosen = it;
        break;
      }
    }
  } else {
    // BestFit
    std::size_t best_rem = std::numeric_limits<std::size_t>::max();
    for (auto it = free_list_.begin(); it != free_list_.end(); ++it) {
      if (!it->allocated && it->size >= size) {
        std::size_t rem = it->size - size;
        if (rem < best_rem) {
          best_rem = rem;
          chosen = it;
        }
      }
    }
  }

  if (chosen == free_list_.end()) {
    auto frag = fragmentation();
    return std::unexpected(MemoryError::oom(size, frag.free_bytes));
  }

  core::HeapBlockId block_id{next_block_id_++};
  std::uint32_t base_addr = chosen->address;

  if (chosen->size > size) {
    // Split block
    BlockRecord remaining{base_addr + static_cast<std::uint32_t>(size), chosen->size - size, false, core::Pid{0}, core::HeapBlockId{0}};
    chosen->size = size;
    chosen->allocated = true;
    chosen->owner = pid;
    chosen->block_id = block_id;
    free_list_.insert(std::next(chosen), remaining);
  } else {
    chosen->allocated = true;
    chosen->owner = pid;
    chosen->block_id = block_id;
  }

  active_blocks_[block_id] = chosen;
  return HeapBlock{block_id, PhysicalAddress{base_addr}, size};
}

std::expected<void, MemoryError> ContiguousHeapAllocator::free([[maybe_unused]] core::Pid pid, core::HeapBlockId id) {
  auto it = active_blocks_.find(id);
  if (it == active_blocks_.end()) {
    return std::unexpected(MemoryError::invalid_block(id));
  }

  auto block_it = it->second;
  block_it->allocated = false;
  block_it->owner = core::Pid{0};
  block_it->block_id = core::HeapBlockId{0};
  active_blocks_.erase(it);

  coalesce();
  return {};
}

FragmentationReport ContiguousHeapAllocator::fragmentation() const noexcept {
  FragmentationReport rep;
  rep.total_bytes = total_capacity_;
  for (const auto& blk : free_list_) {
    if (blk.allocated) {
      rep.allocated_bytes += blk.size;
    } else {
      rep.free_bytes += blk.size;
      rep.largest_free_block = std::max(rep.largest_free_block, blk.size);
    }
  }
  if (rep.free_bytes > 0) {
    rep.external_fragmentation = 1.0 - (static_cast<double>(rep.largest_free_block) / static_cast<double>(rep.free_bytes));
  }
  return rep;
}

// --- BuddyAllocator ---

BuddyAllocator::BuddyAllocator(std::size_t total_capacity_bytes, std::uint32_t base_physical_offset)
    : total_capacity_(total_capacity_bytes), base_offset_(base_physical_offset) {
  // Arredonda para potência de 2
  std::size_t pow2 = 1;
  while (pow2 < total_capacity_bytes) pow2 <<= 1;
  total_capacity_ = pow2;

  nodes_.push_back(BuddyNode{base_offset_, total_capacity_, false, false, core::Pid{0}, core::HeapBlockId{0}});
}

std::expected<HeapBlock, MemoryError> BuddyAllocator::allocate(core::Pid pid, std::size_t size) {
  if (size == 0) size = 1;
  std::size_t target_size = 64;  // bloco mínimo 64 bytes
  while (target_size < size) target_size <<= 1;

  if (target_size > total_capacity_) {
    return std::unexpected(MemoryError::oom(size, 0));
  }

  // Encontra ou cria bloco livre de target_size
  int best_node = -1;
  for (std::size_t i = 0; i < nodes_.size(); ++i) {
    if (!nodes_[i].allocated && !nodes_[i].split && nodes_[i].size >= target_size) {
      if (best_node == -1 || nodes_[i].size < nodes_[static_cast<std::size_t>(best_node)].size) {
        best_node = static_cast<int>(i);
      }
    }
  }

  if (best_node == -1) {
    return std::unexpected(MemoryError::oom(size, 0));
  }

  // Divide até chegar em target_size
  std::size_t cur = static_cast<std::size_t>(best_node);
  while (nodes_[cur].size > target_size) {
    std::size_t half = nodes_[cur].size / 2;
    nodes_[cur].split = true;

    BuddyNode left{nodes_[cur].address, half, false, false, core::Pid{0}, core::HeapBlockId{0}};
    BuddyNode right{nodes_[cur].address + static_cast<std::uint32_t>(half), half, false, false, core::Pid{0}, core::HeapBlockId{0}};

    nodes_.push_back(left);
    nodes_.push_back(right);
    cur = nodes_.size() - 2;  // escolhe o filho esquerdo
  }

  core::HeapBlockId block_id{next_block_id_++};
  nodes_[cur].allocated = true;
  nodes_[cur].owner = pid;
  nodes_[cur].block_id = block_id;

  allocated_nodes_[block_id] = cur;
  return HeapBlock{block_id, PhysicalAddress{nodes_[cur].address}, size};
}

std::expected<void, MemoryError> BuddyAllocator::free([[maybe_unused]] core::Pid pid, core::HeapBlockId id) {
  auto it = allocated_nodes_.find(id);
  if (it == allocated_nodes_.end()) {
    return std::unexpected(MemoryError::invalid_block(id));
  }
  std::size_t idx = it->second;
  nodes_[idx].allocated = false;
  nodes_[idx].owner = core::Pid{0};
  nodes_[idx].block_id = core::HeapBlockId{0};
  allocated_nodes_.erase(it);
  return {};
}

FragmentationReport BuddyAllocator::fragmentation() const noexcept {
  FragmentationReport rep;
  rep.total_bytes = total_capacity_;
  for (const auto& n : nodes_) {
    if (!n.split) {
      if (n.allocated) {
        rep.allocated_bytes += n.size;
      } else {
        rep.free_bytes += n.size;
        rep.largest_free_block = std::max(rep.largest_free_block, n.size);
      }
    }
  }
  if (rep.free_bytes > 0) {
    rep.external_fragmentation = 1.0 - (static_cast<double>(rep.largest_free_block) / static_cast<double>(rep.free_bytes));
  }
  return rep;
}

}  // namespace nvos::mem
