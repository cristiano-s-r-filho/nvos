#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

#include "nvos/core/ids.hpp"
#include "nvos/mem/types.hpp"

namespace nvos::mem {

// Software Translation Lookaside Buffer (TLB)
// Cache totalmente associativa de traduções (Pid, VPN) -> FrameId.
class SoftwareTlb {
 public:
  explicit SoftwareTlb(std::size_t capacity = 8) : capacity_(capacity) {}

  struct Entry {
    core::Pid     pid;
    std::uint32_t vpn;
    FrameId       frame;
  };

  [[nodiscard]] std::optional<FrameId> lookup(core::Pid pid, std::uint32_t vpn) {
    for (std::size_t i = 0; i < entries_.size(); ++i) {
      if (entries_[i].pid == pid && entries_[i].vpn == vpn) {
        ++hits_;
        // Move para a frente para manter ordem LRU
        Entry e = entries_[i];
        entries_.erase(entries_.begin() + static_cast<std::ptrdiff_t>(i));
        entries_.push_front(e);
        return e.frame;
      }
    }
    ++misses_;
    return std::nullopt;
  }

  void insert(core::Pid pid, std::uint32_t vpn, FrameId frame) {
    // Se já existe, atualiza
    for (auto it = entries_.begin(); it != entries_.end(); ++it) {
      if (it->pid == pid && it->vpn == vpn) {
        it->frame = frame;
        return;
      }
    }
    if (entries_.size() >= capacity_) {
      entries_.pop_back();  // evicts LRU victim
    }
    entries_.push_front(Entry{pid, vpn, frame});
  }

  void invalidate_pid(core::Pid pid) {
    std::erase_if(entries_, [pid](const Entry& e) { return e.pid == pid; });
  }

  void flush() {
    entries_.clear();
  }

  [[nodiscard]] std::size_t hits() const noexcept { return hits_; }
  [[nodiscard]] std::size_t misses() const noexcept { return misses_; }
  [[nodiscard]] double hit_ratio() const noexcept {
    std::size_t total = hits_ + misses_;
    return total == 0 ? 0.0 : static_cast<double>(hits_) / static_cast<double>(total);
  }

 private:
  std::size_t       capacity_{8};
  std::deque<Entry> entries_;
  std::size_t       hits_{0};
  std::size_t       misses_{0};
};

}  // namespace nvos::mem
