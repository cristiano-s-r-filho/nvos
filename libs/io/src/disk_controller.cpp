#include "nvos/io/disk_controller.hpp"

#include <algorithm>
#include <cstdlib>

namespace nvos::io {

core::Tick VirtualDiskController::schedule_transfer(core::Pid pid, std::vector<std::uint32_t> sectors, core::Tick current_tick, bool is_write) {
  if (sectors.empty()) {
    sectors.push_back(0);
  }

  // Setor / 32 = cilindro simulado
  std::uint32_t target_cylinder = sectors[0] / 32;
  std::uint64_t seek_ticks = static_cast<std::uint64_t>(std::abs(static_cast<int>(target_cylinder) - static_cast<int>(current_head_cylinder_)));
  current_head_cylinder_ = target_cylinder;

  std::uint64_t transfer_ticks = sectors.size() * 2;
  std::uint64_t rotational_delay = 3;  // atraso fixo de rotação
  std::uint64_t total_latency = seek_ticks + transfer_ticks + rotational_delay;

  core::Tick completion_tick = current_tick + total_latency;

  if (is_write) {
    total_sectors_written_ += sectors.size();
  } else {
    total_sectors_read_ += sectors.size();
  }
  ++total_transfers_;

  pending_queue_.push_back(DiskTransferRequest{
      pid,
      std::move(sectors),
      completion_tick,
      is_write,
  });

  return completion_tick;
}

std::vector<core::Pid> VirtualDiskController::poll_completions(core::Tick current_tick) {
  std::vector<core::Pid> completed;
  auto it = pending_queue_.begin();
  while (it != pending_queue_.end()) {
    if (it->completion_tick <= current_tick) {
      completed.push_back(it->pid);
      it = pending_queue_.erase(it);
    } else {
      ++it;
    }
  }
  return completed;
}

}  // namespace nvos::io
