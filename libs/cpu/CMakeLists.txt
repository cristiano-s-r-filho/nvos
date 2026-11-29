nvos_add_library(cpu
  SOURCES
    src/fcfs.cpp
    src/round_robin.cpp
    src/sjf.cpp
    src/mlfq.cpp
  DEPS
    nvos::core)

if(NVOS_BUILD_TESTS)
  nvos_add_test(nvos_cpu_tests
    SOURCES
      tests/cpu_test.cpp
    DEPS
      nvos::cpu
      nvos::core)
endif()
