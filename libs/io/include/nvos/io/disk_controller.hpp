#pragma once

#include <cstdint>
#include <vector>

#include "nvos/core/ids.hpp"
#include "nvos/core/tick.hpp"

namespace nvos::io {

struct DiskTransferRequest {
  core::Pid                  pid;
  std::vector<std::uint32_t> target_sectors;
  core::Tick                 completion_tick;
  bool                       is_write{false};
};

class VirtualDiskController {
 public:
  explicit VirtualDiskController(std::uint32_t initial_head = 0)
      : current_head_cylinder_(initial_head) {}

  // Agenda transferência DMA de setores e calcula latência (Seek + Rotação + Transferência)
  core::Tick schedule_transfer(core::Pid pid, std::vector<std::uint32_t> sectors, core::Tick current_tick, bool is_write = false);

  // Fase 1: Coleta transferências concluídas neste tick
  std::vector<core::Pid> poll_completions(core::Tick current_tick);

  [[nodiscard]] std::size_t pending_transfers_count() const noexcept { return pending_queue_.size(); }
  [[nodiscard]] std::uint64_t total_transfers() const noexcept { return total_transfers_; }
  [[nodiscard]] std::uint64_t total_sectors_read() const noexcept { return total_sectors_read_; }
  [[nodiscard]] std::uint64_t total_sectors_written() const noexcept { return total_sectors_written_; }

 private:
  std::uint32_t                    current_head_cylinder_{0};
  std::vector<DiskTransferRequest> pending_queue_;
  std::uint64_t                    total_transfers_{0};
  std::uint64_t                    total_sectors_read_{0};
  std::uint64_t                    total_sectors_written_{0};
};

}  // namespace nvos::io
