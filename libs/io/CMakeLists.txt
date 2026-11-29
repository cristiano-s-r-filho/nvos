nvos_add_library(io
  SOURCES
    src/disk_controller.cpp
  DEPS
    nvos::core)

if(NVOS_BUILD_TESTS)
  nvos_add_test(nvos_io_tests
    SOURCES
      tests/io_test.cpp
    DEPS
      nvos::io
      nvos::core)
endif()
