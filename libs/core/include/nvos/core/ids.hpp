#pragma once
// Identificadores opacos ("strong typedefs").

#include <compare>
#include <cstdint>

namespace nvos::core {

template <class Tag, class Rep = std::uint32_t>
struct StrongId {
  Rep value{};

  constexpr StrongId() = default;
  constexpr explicit StrongId(Rep v) noexcept : value(v) {}

  friend constexpr auto operator<=>(const StrongId&, const StrongId&) = default;
};

struct PidTag {};
struct PriorityTag {};
struct PageTableTag {};
struct HeapBlockTag {};
struct FileDescriptorTag {};
struct InodeTag {};

using Pid            = StrongId<PidTag>;
using PriorityLevel  = StrongId<PriorityTag, std::uint8_t>;  // 0 = mais alta
using PageTableId    = StrongId<PageTableTag>;
using HeapBlockId    = StrongId<HeapBlockTag>;
using FileDescriptor = StrongId<FileDescriptorTag>;
using InodeId        = StrongId<InodeTag>;

}  // namespace nvos::core
