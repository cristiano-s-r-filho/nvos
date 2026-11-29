add_executable(nvos_cli
  src/main.cpp)

target_link_libraries(nvos_cli PRIVATE
  nvos::core
  nvos::cpu
  nvos::mem
  nvos::kernel
  nvos::scenario
  nvos::trace
  nlohmann_json::nlohmann_json)

nvos_set_warnings(nvos_cli)

set_target_properties(nvos_cli PROPERTIES OUTPUT_NAME "nvos")
