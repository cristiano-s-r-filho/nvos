nvos_add_library(trace
  SOURCES
    src/trace.cpp
  DEPS
    nvos::core
    nvos::kernel
    nlohmann_json::nlohmann_json)
