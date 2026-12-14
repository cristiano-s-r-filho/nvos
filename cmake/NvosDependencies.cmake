# Dependências principais via FetchContent (clone raso para build rápido).
include(FetchContent)
FetchContent_Declare(Catch2        GIT_REPOSITORY https://github.com/catchorg/Catch2.git        GIT_TAG v3.7.1  GIT_SHALLOW TRUE)
FetchContent_Declare(nlohmann_json GIT_REPOSITORY https://github.com/nlohmann/json.git          GIT_TAG v3.11.3 GIT_SHALLOW TRUE)
FetchContent_Declare(tomlplusplus  GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git    GIT_TAG v3.4.0  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(Catch2 nlohmann_json tomlplusplus)
list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
