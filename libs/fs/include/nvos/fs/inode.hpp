#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "nvos/core/ids.hpp"

namespace nvos::fs {

inline constexpr std::size_t kDirectBlocksCount = 12;
inline constexpr std::size_t kBlockSize = 512;
inline constexpr std::size_t kTotalBlocks = 1024;
inline constexpr std::size_t kTotalInodes = 128;

struct Inode {
  core::InodeId                        id{0};
  std::uint64_t                        file_size_bytes{0};
  std::uint16_t                        permissions{0644};
  std::uint16_t                        links_count{1};
  std::array<std::optional<std::uint32_t>, kDirectBlocksCount> direct_blocks{};
  std::optional<std::uint32_t>         single_indirect;
  std::optional<std::uint32_t>         double_indirect;
};

struct Superblock {
  std::uint32_t block_size{kBlockSize};
  std::uint32_t total_blocks{kTotalBlocks};
  std::uint32_t free_blocks{kTotalBlocks};
  std::uint32_t total_inodes{kTotalInodes};
  std::uint32_t free_inodes{kTotalInodes};
};

struct DirectoryEntry {
  std::string   name;
  core::InodeId inode;
};

}  // namespace nvos::fs
