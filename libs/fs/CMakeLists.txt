nvos_add_library(fs
  SOURCES
    src/fs.cpp
  DEPS
    nvos::core)

if(NVOS_BUILD_TESTS)
  nvos_add_test(nvos_fs_tests
    SOURCES
      tests/fs_test.cpp
    DEPS
      nvos::fs
      nvos::core)
endif()
