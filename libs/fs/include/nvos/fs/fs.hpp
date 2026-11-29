#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "nvos/core/ids.hpp"
#include "nvos/fs/inode.hpp"

namespace nvos::fs {

enum class FsErrorKind {
  NotFound,
  InvalidFd,
  DiskFull,
  NoFreeInodes,
  PermissionDenied,
};

struct FsError {
  FsErrorKind kind;
  std::string message;

  static FsError not_found(std::string_view path) {
    return {FsErrorKind::NotFound, "Ficheiro não encontrado: " + std::string(path)};
  }
  static FsError invalid_fd(core::FileDescriptor fd) {
    return {FsErrorKind::InvalidFd, "Descritor de ficheiro inválido: " + std::to_string(fd.value)};
  }
  static FsError disk_full() {
    return {FsErrorKind::DiskFull, "Disco cheio: sem blocos livres disponíveis"};
  }
  static FsError no_free_inodes() {
    return {FsErrorKind::NoFreeInodes, "Tabela de inodes esgotada"};
  }
};

class FileSystem {
 public:
  virtual ~FileSystem() = default;

  [[nodiscard]] virtual std::string_view name() const noexcept = 0;

  virtual std::expected<core::InodeId, FsError> create_file(std::string_view path, std::uint16_t permissions) = 0;
  virtual std::expected<core::FileDescriptor, FsError> open(core::Pid pid, std::string_view path) = 0;
  virtual std::expected<void, FsError> close(core::Pid pid, core::FileDescriptor fd) = 0;

  // Resolução imediata (0 ticks virtuais) de blocos para DMA de leitura
  virtual std::expected<std::vector<std::uint32_t>, FsError> resolve_read_blocks(
      core::FileDescriptor fd, std::size_t offset, std::size_t len) const = 0;

  // Aloca blocos e escreve dados em memória
  virtual std::expected<std::vector<std::uint32_t>, FsError> write_blocks(
      core::FileDescriptor fd, std::size_t offset, const std::vector<std::uint8_t>& data) = 0;

  [[nodiscard]] virtual Superblock superblock() const noexcept = 0;
};

// Implementação em memória de Unix-Style Inode FileSystem
class MockInodeFileSystem final : public FileSystem {
 public:
  MockInodeFileSystem();

  [[nodiscard]] std::string_view name() const noexcept override {
    return "Unix-Style Inode FileSystem";
  }

  std::expected<core::InodeId, FsError> create_file(std::string_view path, std::uint16_t permissions) override;
  std::expected<core::FileDescriptor, FsError> open(core::Pid pid, std::string_view path) override;
  std::expected<void, FsError> close(core::Pid pid, core::FileDescriptor fd) override;

  std::expected<std::vector<std::uint32_t>, FsError> resolve_read_blocks(
      core::FileDescriptor fd, std::size_t offset, std::size_t len) const override;

  std::expected<std::vector<std::uint32_t>, FsError> write_blocks(
      core::FileDescriptor fd, std::size_t offset, const std::vector<std::uint8_t>& data) override;

  [[nodiscard]] Superblock superblock() const noexcept override { return sb_; }
  [[nodiscard]] const Inode* get_inode(core::InodeId id) const;

 private:
  struct OpenFileRecord {
    core::Pid     pid;
    core::InodeId inode_id;
    std::size_t   cursor{0};
  };

  std::optional<std::uint32_t> allocate_block();
  void free_block(std::uint32_t block_id);

  Superblock                                   sb_;
  std::vector<bool>                            block_bitmap_;
  std::vector<std::optional<Inode>>            inode_table_;
  std::map<std::string, core::InodeId>         root_directory_;
  std::map<core::FileDescriptor, OpenFileRecord> open_files_;
  std::vector<std::array<std::uint8_t, kBlockSize>> disk_blocks_;
  std::uint32_t                                next_fd_{3};  // 0, 1, 2 reservados stdin/stdout/stderr
};

}  // namespace nvos::fs
