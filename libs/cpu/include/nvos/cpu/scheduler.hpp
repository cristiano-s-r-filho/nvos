#pragma once

#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

#include "nvos/core/ids.hpp"
#include "nvos/core/tick.hpp"

namespace nvos::cpu {

enum class SchedulingAction {
  Continue,  // Mantém processo atual na CPU
  Yield,     // Processo cede CPU voluntariamente (ex: E/S, sleep)
  Preempt,   // Processo sofre preempção (quantum expirado ou prioridade mais alta)
};

[[nodiscard]] constexpr std::string_view to_string(SchedulingAction action) noexcept {
  switch (action) {
    case SchedulingAction::Continue: return "Continue";
    case SchedulingAction::Yield:    return "Yield";
    case SchedulingAction::Preempt:  return "Preempt";
  }
  return "Unknown";
}

enum class SchedulerErrorKind {
  DuplicateProcess,
  ProcessNotFound,
  InternalCorruption,
};

struct SchedulerError {
  SchedulerErrorKind kind;
  std::string        message;

  static SchedulerError duplicate(core::Pid pid) {
    return {SchedulerErrorKind::DuplicateProcess, "PID duplicado no escalonador: " + std::to_string(pid.value)};
  }
  static SchedulerError not_found(core::Pid pid) {
    return {SchedulerErrorKind::ProcessNotFound, "PID não encontrado no escalonador: " + std::to_string(pid.value)};
  }
  static SchedulerError corruption(std::string msg) {
    return {SchedulerErrorKind::InternalCorruption, std::move(msg)};
  }
};

class Scheduler {
 public:
  virtual ~Scheduler() = default;

  [[nodiscard]] virtual std::string_view name() const noexcept = 0;

  // Matricula um processo recém-chegado ou acordado na fila de prontos.
  virtual std::expected<void, SchedulerError> add_process(core::Pid pid, core::PriorityLevel priority) = 0;

  // Seleciona o próximo processo para correr na CPU.
  virtual std::expected<std::optional<core::Pid>, SchedulerError> schedule_next(core::Tick current_tick) = 0;

  // Avança contabilidade de quantum para o processo em execução a cada tick.
  virtual std::expected<SchedulingAction, SchedulerError> tick(std::optional<core::Pid> running_pid) = 0;

  // Notifica o escalonador que um processo bloqueou (E/S, page fault, sleep).
  virtual std::expected<void, SchedulerError> on_process_blocked(core::Pid pid) = 0;

  // Notifica o escalonador que um processo terminou.
  virtual std::expected<void, SchedulerError> on_process_terminated(core::Pid pid) = 0;

  // Informa se há pelo menos um processo aguardando na fila de prontos.
  [[nodiscard]] virtual bool has_ready_processes() const noexcept = 0;

  // Informa o custo configurado de troca de contexto (usado por políticas adaptativas como ADAPT-OS).
  virtual void set_context_switch_overhead([[maybe_unused]] std::uint32_t overhead_ticks) noexcept {}

  // Hooks opcionais para escalonadores que usam metadados (SJF/SRTF, EDF, CFS, Autoral) ou tempo global (MLFQ).
  virtual void notify_process_metadata([[maybe_unused]] core::Pid pid,
                                       [[maybe_unused]] std::uint64_t remaining_cpu_ticks,
                                       [[maybe_unused]] std::optional<core::Tick> deadline,
                                       [[maybe_unused]] core::PriorityLevel priority) {}

  virtual void on_cpu_tick_consumed([[maybe_unused]] core::Pid pid) {}

  virtual void on_tick_begin([[maybe_unused]] core::Tick now) {}

  virtual void on_idle_tick() {}

  // Indica se um processo recém-chegado/acordado na fila de prontos deve preemptar
  // o processo em execução antes de este consumir o tick atual (ex: Priority, EDF, SRTF, CFS, Autoral).
  [[nodiscard]] virtual bool should_preempt_on_arrival([[maybe_unused]] core::Pid running_pid) const {
    return false;
  }
};

}  // namespace nvos::cpu
