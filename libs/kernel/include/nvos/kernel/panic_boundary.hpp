#pragma once

#include <exception>
#include <expected>
#include <functional>
#include <string>
#include <type_traits>

#include "nvos/core/error.hpp"

namespace nvos::kernel {

struct SimulatedKernelPanic {
  std::string subsystem;
  std::string reason;
};

// Fronteira de isolamento de pânico (Panic Boundary)
// Captura exceções em algoritmos de utilizadores/estudantes sem abortar o processo hospedeiro.
template <class F>
auto safe_subsystem_dispatch(std::string_view subsystem, F&& action)
    -> std::expected<std::invoke_result_t<F>, SimulatedKernelPanic> {
  using R = std::invoke_result_t<F>;
  try {
    if constexpr (std::is_void_v<R>) {
      action();
      return {};
    } else {
      return action();
    }
  } catch (const std::exception& e) {
    return std::unexpected(SimulatedKernelPanic{std::string(subsystem), e.what()});
  } catch (...) {
    return std::unexpected(SimulatedKernelPanic{std::string(subsystem), "Exceção desconhecida"});
  }
}

}  // namespace nvos::kernel
