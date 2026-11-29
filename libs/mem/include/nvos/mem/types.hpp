#pragma once

#include <compare>
#include <cstddef>
#include <cstdint>
#include <string>
#include <variant>

#include "nvos/core/ids.hpp"
#include "nvos/core/tick.hpp"

namespace nvos::mem {

struct VirtualAddress {
  std::uint32_t value{};

  constexpr VirtualAddress() = default;
  constexpr explicit VirtualAddress(std::uint32_t v) noexcept : value(v) {}

  friend constexpr auto operator<=>(const VirtualAddress&, const VirtualAddress&) = default;

  // Bits [31..22] (10 bits)
  [[nodiscard]] constexpr std::uint32_t directory_index() const noexcept {
    return (value >> 22) & 0x3FF;
  }
  // Bits [21..12] (10 bits)
  [[nodiscard]] constexpr std::uint32_t table_index() const noexcept {
    return (value >> 12) & 0x3FF;
  }
  // Bits [11..0] (12 bits) - offset em página de 4KB (4096 bytes)
  [[nodiscard]] constexpr std::uint32_t offset() const noexcept {
    return value & 0xFFF;
  }
  // Número de página virtual (VPN: 20 bits mais significativos)
  [[nodiscard]] constexpr std::uint32_t vpn() const noexcept {
    return value >> 12;
  }
};

struct PhysicalAddress {
  std::uint32_t value{};

  constexpr PhysicalAddress() = default;
  constexpr explicit PhysicalAddress(std::uint32_t v) noexcept : value(v) {}

  friend constexpr auto operator<=>(const PhysicalAddress&, const PhysicalAddress&) = default;

  [[nodiscard]] constexpr std::uint32_t frame_index() const noexcept {
    return value >> 12;
  }
  [[nodiscard]] constexpr std::uint32_t offset() const noexcept {
    return value & 0xFFF;
  }
};

struct FrameId {
  std::uint32_t value{};

  constexpr FrameId() = default;
  constexpr explicit FrameId(std::uint32_t v) noexcept : value(v) {}

  friend constexpr auto operator<=>(const FrameId&, const FrameId&) = default;
};

struct HeapBlock {
  core::HeapBlockId id;
  PhysicalAddress   base_addr;
  std::size_t       size_bytes;

  [[nodiscard]] bool overlaps(const HeapBlock& other) const noexcept {
    std::uint32_t a_start = base_addr.value;
    std::uint32_t a_end   = a_start + static_cast<std::uint32_t>(size_bytes);
    std::uint32_t b_start = other.base_addr.value;
    std::uint32_t b_end   = b_start + static_cast<std::uint32_t>(other.size_bytes);
    return std::max(a_start, b_start) < std::min(a_end, b_end);
  }
};

struct FragmentationReport {
  std::size_t total_bytes{0};
  std::size_t allocated_bytes{0};
  std::size_t free_bytes{0};
  std::size_t largest_free_block{0};
  double      external_fragmentation{0.0};  // 1.0 - (largest_free / free)
  double      internal_fragmentation{0.0};
};

struct MemoryAccessRecord {
  core::Tick       tick{0};
  core::Pid        pid{0};
  VirtualAddress   virtual_addr{0};
  std::uint32_t    vpn{0};
  bool             tlb_hit{false};
  bool             page_hit{false};  // true se já estava residente na RAM; false se causou page fault
  FrameId          frame{0};
  std::string      details;
};

// Faults (Tier 1 - eventos esperados da arquitetura simulada)
struct PageFault {
  core::Pid      pid;
  VirtualAddress virtual_addr;
  bool operator==(const PageFault&) const = default;
};

struct ProtectionViolation {
  core::Pid      pid;
  VirtualAddress virtual_addr;
  bool operator==(const ProtectionViolation&) const = default;
};

using MemoryFault = std::variant<PageFault, ProtectionViolation>;

// Errors (Falhas de alocação ou handles inválidos)
enum class MemoryErrorKind {
  OutOfMemory,
  InvalidBlockId,
  MissingPageTable,
  InternalCorruption,
};

struct MemoryError {
  MemoryErrorKind kind;
  std::string     message;

  static MemoryError oom(std::size_t req, std::size_t avail) {
    return {MemoryErrorKind::OutOfMemory,
            "Memória esgotada: requisitado " + std::to_string(req) + " bytes, disponível " + std::to_string(avail) + " bytes"};
  }
  static MemoryError invalid_block(core::HeapBlockId id) {
    return {MemoryErrorKind::InvalidBlockId, "HeapBlockId inválido: " + std::to_string(id.value)};
  }
  static MemoryError missing_page_table(core::Pid pid) {
    return {MemoryErrorKind::MissingPageTable, "Tabela de páginas inexistente para PID: " + std::to_string(pid.value)};
  }
};

}  // namespace nvos::mem
