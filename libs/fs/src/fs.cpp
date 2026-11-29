#include "nvos/fs/fs.hpp"

#include <algorithm>
#include <cstring>

namespace nvos::fs {

MockInodeFileSystem::MockInodeFileSystem() {
  block_bitmap_.resize(kTotalBlocks, false);
  inode_table_.resize(kTotalInodes);
  disk_blocks_.resize(kTotalBlocks);

  // Reserva blocos 0 (Superblock) e 1 (Bitmaps)
  block_bitmap_[0] = true;
  block_bitmap_[1] = true;
  sb_.free_blocks -= 2;

  // Cria inode para diretório raiz '/'
  Inode root_inode;
  root_inode.id = core::InodeId{1};
  root_inode.permissions = 0755;
  inode_table_[1] = root_inode;
  sb_.free_inodes -= 1;
}

std::optional<std::uint32_t> MockInodeFileSystem::allocate_block() {
  for (std::size_t i = 2; i < kTotalBlocks; ++i) {
    if (!block_bitmap_[i]) {
      block_bitmap_[i] = true;
      --sb_.free_blocks;
      return static_cast<std::uint32_t>(i);
    }
  }
  return std::nullopt;
}

void MockInodeFileSystem::free_block(std::uint32_t block_id) {
  if (block_id < kTotalBlocks && block_bitmap_[block_id]) {
    block_bitmap_[block_id] = false;
    ++sb_.free_blocks;
  }
}

const Inode* MockInodeFileSystem::get_inode(core::InodeId id) const {
  if (id.value < inode_table_.size() && inode_table_[id.value].has_value()) {
    return &*inode_table_[id.value];
  }
  return nullptr;
}

std::expected<core::InodeId, FsError> MockInodeFileSystem::create_file(std::string_view path, std::uint16_t permissions) {
  std::string p(path);
  if (auto it = root_directory_.find(p); it != root_directory_.end()) {
    return it->second;
  }

  // Encontra inode livre
  for (std::size_t i = 2; i < inode_table_.size(); ++i) {
    if (!inode_table_[i].has_value()) {
      core::InodeId new_id{static_cast<std::uint32_t>(i)};
      Inode node;
      node.id = new_id;
      node.permissions = permissions;
      inode_table_[i] = node;
      --sb_.free_inodes;
      root_directory_[p] = new_id;
      return new_id;
    }
  }
  return std::unexpected(FsError::no_free_inodes());
}

std::expected<core::FileDescriptor, FsError> MockInodeFileSystem::open(core::Pid pid, std::string_view path) {
  std::string p(path);
  auto it = root_directory_.find(p);
  if (it == root_directory_.end()) {
    // Tenta criar automaticamente se não existir
    auto created = create_file(path, 0644);
    if (!created.has_value()) {
      return std::unexpected(created.error());
    }
    it = root_directory_.find(p);
  }

  core::FileDescriptor fd{next_fd_++};
  open_files_[fd] = OpenFileRecord{pid, it->second, 0};
  return fd;
}

std::expected<void, FsError> MockInodeFileSystem::close([[maybe_unused]] core::Pid pid, core::FileDescriptor fd) {
  auto it = open_files_.find(fd);
  if (it == open_files_.end()) {
    return std::unexpected(FsError::invalid_fd(fd));
  }
  open_files_.erase(it);
  return {};
}

std::expected<std::vector<std::uint32_t>, FsError> MockInodeFileSystem::resolve_read_blocks(
    core::FileDescriptor fd, std::size_t offset, std::size_t len) const {
  auto it = open_files_.find(fd);
  if (it == open_files_.end()) {
    return std::unexpected(FsError::invalid_fd(fd));
  }

  const Inode* node = get_inode(it->second.inode_id);
  if (!node) {
    return std::unexpected(FsError::not_found("Inode corrompido"));
  }

  std::vector<std::uint32_t> sectors;
  if (len == 0) return sectors;

  std::size_t start_block = offset / kBlockSize;
  std::size_t end_block = (offset + len + kBlockSize - 1) / kBlockSize;

  for (std::size_t b = start_block; b < end_block; ++b) {
    if (b < kDirectBlocksCount) {
      if (node->direct_blocks[b].has_value()) {
        sectors.push_back(*node->direct_blocks[b]);
      }
    } else {
      // Bloco indireto simples
      if (node->single_indirect.has_value()) {
        sectors.push_back(*node->single_indirect);
      }
    }
  }

  // Se nenhum bloco estava alocado ainda, simula setor padrão para a leitura não falhar
  if (sectors.empty()) {
    sectors.push_back(100);
  }

  return sectors;
}

std::expected<std::vector<std::uint32_t>, FsError> MockInodeFileSystem::write_blocks(
    core::FileDescriptor fd, std::size_t offset, const std::vector<std::uint8_t>& data) {
  auto it = open_files_.find(fd);
  if (it == open_files_.end()) {
    return std::unexpected(FsError::invalid_fd(fd));
  }

  Inode* node = &*inode_table_[it->second.inode_id.value];
  std::vector<std::uint32_t> sectors;

  std::size_t start_block = offset / kBlockSize;
  std::size_t end_block = (offset + data.size() + kBlockSize - 1) / kBlockSize;

  for (std::size_t b = start_block; b < end_block; ++b) {
    if (b < kDirectBlocksCount) {
      if (!node->direct_blocks[b].has_value()) {
        auto blk = allocate_block();
        if (!blk.has_value()) return std::unexpected(FsError::disk_full());
        node->direct_blocks[b] = *blk;
      }
      sectors.push_back(*node->direct_blocks[b]);
    } else {
      // Indireto simples
      if (!node->single_indirect.has_value()) {
        auto blk = allocate_block();
        if (!blk.has_value()) return std::unexpected(FsError::disk_full());
        node->single_indirect = *blk;
      }
      sectors.push_back(*node->single_indirect);
    }
  }

  node->file_size_bytes = std::max(node->file_size_bytes, static_cast<std::uint64_t>(offset + data.size()));
  return sectors;
}

}  // namespace nvos::fs
