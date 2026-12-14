#pragma once

#include <cstdint>
#include <deque>
#include <expected>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include "nvos/core/ids.hpp"
#include "nvos/core/tick.hpp"
#include "nvos/mem/types.hpp"

namespace nvos::mem {

enum class ReplacementPolicyKind {
  Fifo,
  Lru,
  Clock,
};

struct PageTableEntry {
  bool          valid{false};
  FrameId       frame{0};
  bool          dirty{false};
  bool          referenced{false};  // use_bit para Clock
  core::Tick    last_accessed{0};
  core::Tick    loaded_at{0};
};

// Segundo nível: Tabela de Páginas (1024 entradas de 4KB)
struct PageTable {
  std::vector<PageTableEntry> entries{1024};
};

// Primeiro nível: Diretório de Páginas (1024 ponteiros para PageTable)
struct PageDirectory {
  std::vector<std::unique_ptr<PageTable>> tables{1024};
};

// Gerenciador de quadros físicos (Physical Frame Pool) e substituição de páginas
class FrameManager {
 public:
  explicit FrameManager(std::size_t total_frames = 64,
                        ReplacementPolicyKind policy = ReplacementPolicyKind::Clock)
      : total_frames_(total_frames), policy_(policy) {
    frames_.resize(total_frames);
    for (std::uint32_t i = 0; i < total_frames; ++i) {
      free_frames_.push_back(FrameId{i});
    }
  }

  struct FrameInfo {
    bool          allocated{false};
    core::Pid     owner_pid{0};
    std::uint32_t vpn{0};
    bool          use_bit{false};
    core::Tick    last_access{0};
    core::Tick    allocated_at{0};
  };

  [[nodiscard]] std::size_t total_frames() const noexcept { return total_frames_; }
  [[nodiscard]] std::size_t free_frames_count() const noexcept { return free_frames_.size(); }
  [[nodiscard]] std::size_t allocated_frames_count() const noexcept { return total_frames_ - free_frames_.size(); }

  std::optional<FrameId> allocate_free_frame(core::Pid pid, std::uint32_t vpn, core::Tick now) {
    if (free_frames_.empty()) return std::nullopt;
    FrameId id = free_frames_.front();
    free_frames_.pop_front();
    frames_[id.value] = FrameInfo{true, pid, vpn, true, now, now};
    fifo_queue_.push_back(id);
    return id;
  }

  // Seleciona uma vítima segundo a política configurada
  FrameId select_victim_frame(core::Tick now) {
    if (policy_ == ReplacementPolicyKind::Fifo) {
      if (!fifo_queue_.empty()) {
        FrameId victim = fifo_queue_.front();
        fifo_queue_.pop_front();
        fifo_queue_.push_back(victim);
        return victim;
      }
    } else if (policy_ == ReplacementPolicyKind::Lru) {
      // Procura o quadro com o last_access mais antigo
      std::uint32_t best_idx = 0;
      core::Tick oldest_tick = now;
      for (std::uint32_t i = 0; i < total_frames_; ++i) {
        if (frames_[i].allocated && frames_[i].last_access <= oldest_tick) {
          oldest_tick = frames_[i].last_access;
          best_idx = i;
        }
      }
      return FrameId{best_idx};
    } else {
      // Clock (Segunda Chance)
      for (std::size_t loop = 0; loop < total_frames_ * 2; ++loop) {
        std::size_t idx = clock_hand_ % total_frames_;
        clock_hand_ = (clock_hand_ + 1) % total_frames_;
        if (!frames_[idx].allocated) continue;
        if (frames_[idx].use_bit) {
          frames_[idx].use_bit = false;  // segunda chance
        } else {
          return FrameId{static_cast<std::uint32_t>(idx)};
        }
      }
    }
    return FrameId{0};
  }

  void free_frame(FrameId id) {
    if (id.value < total_frames_) {
      frames_[id.value].allocated = false;
      free_frames_.push_back(id);
      std::erase(fifo_queue_, id);
    }
  }

  void touch_frame(FrameId id, core::Tick now) {
    if (id.value < total_frames_) {
      frames_[id.value].use_bit = true;
      frames_[id.value].last_access = now;
    }
  }

  FrameInfo& get_frame_info(FrameId id) { return frames_[id.value]; }

 private:
  std::size_t             total_frames_{64};
  ReplacementPolicyKind   policy_{ReplacementPolicyKind::Clock};
  std::vector<FrameInfo>  frames_;
  std::deque<FrameId>     free_frames_;
  std::deque<FrameId>     fifo_queue_;
  std::size_t             clock_hand_{0};
};

}  // namespace nvos::mem
