nvos_add_library(scenario
  SOURCES
    src/parser.cpp
  DEPS
    nvos::core
    tomlplusplus::tomlplusplus)

if(NVOS_BUILD_TESTS)
  nvos_add_test(nvos_scenario_tests
    SOURCES
      tests/scenario_test.cpp
    DEPS
      nvos::scenario
      nvos::core)
endif()
