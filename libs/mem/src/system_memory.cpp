#include "nvos/mem/system_memory.hpp"

namespace nvos::mem {

PageDirectory& SystemMemoryManager::get_or_create_page_dir(core::Pid pid) {
  return page_directories_[pid];
}

std::expected<PhysicalAddress, MemoryFault> SystemMemoryManager::translate(core::Pid pid, VirtualAddress virtual_addr, core::Tick now) {
  std::uint32_t vpn = virtual_addr.vpn();
  ++page_accesses_count_;

  // 1. Consulta a TLB rápida (0 ticks adicionais)
  if (auto frame = tlb_.lookup(pid, vpn); frame.has_value()) {
    ++page_hits_count_;
    frame_mgr_.touch_frame(*frame, now);
    std::uint32_t phys = (frame->value << 12) | virtual_addr.offset();

    access_history_.push_back(MemoryAccessRecord{
        now, pid, virtual_addr, vpn, true, true, *frame, "TLB Hit (0 extra ticks)"});

    return PhysicalAddress{phys};
  }

  // 2. TLB Miss: percorre a tabela de páginas de dois níveis (+1 tick de latência)
  auto& dir = get_or_create_page_dir(pid);
  std::uint32_t d_idx = virtual_addr.directory_index();
  std::uint32_t t_idx = virtual_addr.table_index();

  if (!dir.tables[d_idx]) {
    // Diretório não alocado -> Falta de página
    ++page_faults_count_;
    access_history_.push_back(MemoryAccessRecord{
        now, pid, virtual_addr, vpn, false, false, FrameId{0}, "TLB Miss & Page Directory Miss -> Page Fault"});
    return std::unexpected(PageFault{pid, virtual_addr});
  }

  auto& table = *dir.tables[d_idx];
  auto& pte = table.entries[t_idx];

  if (!pte.valid) {
    // Entrada inválida -> Falta de página
    ++page_faults_count_;
    access_history_.push_back(MemoryAccessRecord{
        now, pid, virtual_addr, vpn, false, false, FrameId{0}, "TLB Miss & PTE Invalid -> Page Fault (Disk Swap Required)"});
    return std::unexpected(PageFault{pid, virtual_addr});
  }

  // Sucesso na tradução via tabela de páginas
  ++page_hits_count_;
  pte.referenced = true;
  pte.last_accessed = now;
  frame_mgr_.touch_frame(pte.frame, now);

  // Insere na TLB
  tlb_.insert(pid, vpn, pte.frame);

  access_history_.push_back(MemoryAccessRecord{
      now, pid, virtual_addr, vpn, false, true, pte.frame, "TLB Miss & Page Table Hit -> Frame " + std::to_string(pte.frame.value)});

  std::uint32_t phys = (pte.frame.value << 12) | virtual_addr.offset();
  return PhysicalAddress{phys};
}

std::expected<FrameId, MemoryError> SystemMemoryManager::handle_page_fault(MemoryFault fault, core::Tick now) {
  return std::visit([this, now](const auto& f) -> std::expected<FrameId, MemoryError> {
    using T = std::decay_t<decltype(f)>;
    if constexpr (std::is_same_v<T, PageFault>) {
      core::Pid pid = f.pid;
      VirtualAddress vaddr = f.virtual_addr;
      std::uint32_t vpn = vaddr.vpn();
      std::uint32_t d_idx = vaddr.directory_index();
      std::uint32_t t_idx = vaddr.table_index();

      auto& dir = get_or_create_page_dir(pid);
      if (!dir.tables[d_idx]) {
        dir.tables[d_idx] = std::make_unique<PageTable>();
      }
      auto& table = *dir.tables[d_idx];

      // Aloca um quadro livre se houver, ou expulsa uma vítima
      FrameId target_frame{0};
      if (auto free_f = frame_mgr_.allocate_free_frame(pid, vpn, now); free_f.has_value()) {
        target_frame = *free_f;
      } else {
        // Sem quadros livres: executa a política de substituição (Clock / LRU / FIFO)
        target_frame = frame_mgr_.select_victim_frame(now);

        // Invalida a entrada da vítima na tabela de páginas anterior
        auto& victim_info = frame_mgr_.get_frame_info(target_frame);
        if (victim_info.allocated) {
          tlb_.invalidate_pid(victim_info.owner_pid);
          if (auto vit = page_directories_.find(victim_info.owner_pid); vit != page_directories_.end()) {
            std::uint32_t v_d = (victim_info.vpn >> 10) & 0x3FF;
            std::uint32_t v_t = victim_info.vpn & 0x3FF;
            if (vit->second.tables[v_d]) {
              vit->second.tables[v_d]->entries[v_t].valid = false;
            }
          }
        }

        // Atribui ao novo processo
        victim_info.allocated = true;
        victim_info.owner_pid = pid;
        victim_info.vpn = vpn;
        victim_info.use_bit = true;
        victim_info.last_access = now;
      }

      auto& pte = table.entries[t_idx];
      pte.valid = true;
      pte.frame = target_frame;
      pte.referenced = true;
      pte.last_accessed = now;
      pte.loaded_at = now;

      tlb_.insert(pid, vpn, target_frame);
      return target_frame;
    } else {
      return std::unexpected(MemoryError{MemoryErrorKind::InternalCorruption, "Protection violation"});
    }
  }, fault);
}

std::expected<HeapBlock, MemoryError> SystemMemoryManager::allocate_heap(core::Pid pid, std::size_t size_bytes) {
  return heap_allocator_->allocate(pid, size_bytes);
}

std::expected<void, MemoryError> SystemMemoryManager::free_heap(core::Pid pid, core::HeapBlockId block_id) {
  return heap_allocator_->free(pid, block_id);
}

void SystemMemoryManager::on_process_terminated(core::Pid pid) {
  tlb_.invalidate_pid(pid);
  page_directories_.erase(pid);
}

}  // namespace nvos::mem
