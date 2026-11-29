#include <catch2/catch_test_macros.hpp>

#include "nvos/fs/fs.hpp"

using namespace nvos::fs;
using namespace nvos::core;

TEST_CASE("MockInodeFileSystem: criação de ficheiros, open, write e resolve_read_blocks", "[fs][inode]") {
  MockInodeFileSystem fs;
  Pid p1{1};

  auto ino = fs.create_file("/etc/passwd", 0644);
  REQUIRE(ino.has_value());

  auto fd = fs.open(p1, "/etc/passwd");
  REQUIRE(fd.has_value());

  // Escreve 1200 bytes (ocupará 3 blocos de 512 bytes)
  std::vector<std::uint8_t> payload(1200, 0xAA);
  auto written_sectors = fs.write_blocks(*fd, 0, payload);
  REQUIRE(written_sectors.has_value());
  REQUIRE(written_sectors->size() == 3);

  // Lê os primeiros 600 bytes (deve mapear para os 2 primeiros blocos)
  auto read_sectors = fs.resolve_read_blocks(*fd, 0, 600);
  REQUIRE(read_sectors.has_value());
  REQUIRE(read_sectors->size() == 2);
  REQUIRE((*read_sectors)[0] == (*written_sectors)[0]);
  REQUIRE((*read_sectors)[1] == (*written_sectors)[1]);

  REQUIRE(fs.close(p1, *fd).has_value());
}
