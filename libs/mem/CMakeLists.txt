nvos_add_library(mem
  SOURCES
    src/allocators.cpp
    src/system_memory.cpp
  DEPS
    nvos::core)

if(NVOS_BUILD_TESTS)
  nvos_add_test(nvos_mem_tests
    SOURCES
      tests/mem_test.cpp
    DEPS
      nvos::mem
      nvos::core)
endif()
