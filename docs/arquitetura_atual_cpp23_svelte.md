# Arquitetura Implementada do `nvos` (C++23 + Svelte/Vite)

## 1. Visão Geral e Evolução Arquitetural (ADR)

Durante a concepção inicial do projeto (registrada em [`concepts_brief.md`](concepts_brief.md) e [`designs/`](designs/)), os subsistemas foram desenhados sobre o modelo clássico de Sistemas Operacionais de Andrew S. Tanenbaum (*Modern Operating Systems*) inicialmente utilizando Rust. Por decisão da equipe (`9e12b8f`), toda a arquitetura foi consolidada em **C++23 moderno** gerenciado por **CMake + Catch2**, mantendo 100% dos invariantes arquiteturais planejados, e acoplada a uma aplicação Web reativa em **Svelte 4 + TypeScript + Vite** (`apps/web/`).

### Princípios de Engenharia Mantidos
1. **Determinismo Estrito:** Nenhum escalonador ou subsistema depende de threads reais do SO hospedeiro, timers assíncronos ou tabelas hash não-determinísticas. Toda a simulação avança sob um relógio lógico `nvos::core::Tick` (`uint64_t`), contêineres ordenados (`std::map`, `std::deque`, `std::vector`) e PRNG padrão ISO `std::mt19937_64` controlado por `seed`.
2. **Propriedade Centralizada de PCBs em Arena Geracional:** Os *Process Control Blocks* (`ProcessControlBlock`) residem exclusivamente em `nvos::core::Arena<ProcessControlBlock>` dentro do `Kernel`, referenciados por `Handle` e `Pid`. Subsistemas externos recebem apenas metadados estritamente necessários (`Pid`, `PriorityLevel`, `deadline`, `remaining_cpu_ticks`), eliminando acoplamento circular.
3. **Máquina de Estados Tipada e Tratamento Explícito de Erros:** Estados de processo (`New`, `Ready`, `Running`, `Blocked`, `Sleeping`, `Terminated`) e tokens da fita de execução (`Cpu`, `MemoryRead`, `MemoryWrite`, `Alloc`, `Free`, `FileRead`, `FileWrite`, `Sleep`, `Exit`) são modelados com `std::variant` e transições validadas exclusivamente por `core::transition_to(...) -> std::expected<void, EngineError>`. Fronteiras de erro no kernel são protegidas por `safe_subsystem_dispatch`.

---

## 2. Decomposição Modular (`libs/` e `apps/`)

| Módulo | Namespace / Stack | Responsabilidade |
| :--- | :--- | :--- |
| `libs/core` | `nvos::core` (C++23) | Tipos fortes (`Pid`, `Tick`, `PriorityLevel`, `FrameId`), `Clock`, `Arena` geracional e máquina de estados do `ProcessControlBlock`. |
| `libs/cpu` | `nvos::cpu` (C++23) | Interface polimórfica `Scheduler` e 9 políticas: `FCFS`, `SJF`, `SRTF`, `RoundRobin`, `Priority`, `EDF`, `CFS-Sim`, `Autoral (ADAPT-OS)` e `MLFQ`. |
| `libs/mem` | `nvos::mem` (C++23) | `SystemMemoryManager`: `SoftwareTlb` associativa LRU, `PageDirectory`/`PageTable` (2 níveis, páginas de 4 KB), `FrameManager` (`Clock`, `LRU`, `FIFO`) e alocadores de heap (`First-Fit`, `Best-Fit`, `Buddy`). |
| `libs/fs` | `nvos::fs` (C++23) | `MockInodeFileSystem`: superbloco, bitmaps e resolução de blocos por inode. |
| `libs/io` | `nvos::io` (C++23) | `VirtualDiskController`: modelagem de transferências DMA com latência determinística. |
| `libs/scenario` | `nvos::scenario` (C++23) | `ScenarioParser`: leitura nativa do JSON da especificação oficial do PDF (incluindo expansão determinística de `num_paginas` via `seed`) e de cenários estendidos em TOML. |
| `libs/trace` | `nvos::trace` (C++23) | Serialização JSON de históricos de `TickSnapshot`. |
| `libs/kernel` | `nvos::kernel` (C++23) | Loop `step_tick()` *Two-Phase Commit*, controle de `context_switch_overhead`, bloqueio por *Page Fault* (`disk_cost`), captura de `TickSnapshot` e agregação de `SimulationMetrics`. |
| `apps/cli` | `nvos` CLI (C++23) | Runner de linha de comando com overrides (`--scheduler`, `--quantum`, `--overhead`, `--disk-cost`, `--seed`, `--delay`, `--memory`), tabela completa, Gantt ANSI colorido e saída `--json`. |
| `apps/web` | Svelte 4 + TS + Vite | Interface visual conectada ao binário nativo via middleware `/api/*` (`simulate`, `compare`, `scenarios`), com editor de processos, Gantt SVG interativo (VCR passo-a-passo + exportação SVG/PNG 2x) e painel comparativo dos 9 escalonadores. |

---

## 3. O Ciclo de Tick *Two-Phase Commit* no `Kernel`

Dentro de `Kernel::step_tick()`, cada unidade de tempo $[t, t+1)$ obedece à seguinte ordem canônica:

1. **Coleta de Hardware (`phase1_collect_hardware_events`):** verifica transferências DMA concluídas até o instante $t$.
2. **Notificação Temporal:** informa o instante $t$ ao escalonador (`on_tick_begin(t)`).
3. **Admissão e Desbloqueio (Passos 1–3):** processos com `arrival_tick <= t`, `wake_at <= t` (`Sleep`) ou `ready_at <= t` (*Page Swap* de *Page Fault* e DMA) transitam para `Ready` e entram na fila do escalonador.
4. **Resolução de Expiração de Fatia na Fronteira (Passo 3b):** caso o processo em execução tenha esgotado seu quantum ao final de $[t-1, t)$, a preempção é efetivada **após** o passo anterior — garantindo que processos recém-chegados em $t$ fiquem à frente na fila FIFO e evitando preempções falsas caso `has_ready_processes()` seja `false`.
5. **Preempção por Chegada/Desbloqueio (Passo 4):** políticas preemptivas dinâmicas (`Priority`, `EDF`, `SRTF`, `CFS-Sim`, `Autoral`) verificam `should_preempt_on_arrival(running_pid)`.
6. **Despacho e Sobrecarga de Contexto (Passos 5–6):** se a CPU estiver livre, `schedule_next(t)` escolhe o próximo PID. Se `last_executed_pid_` pertencer a outro processo (inclusive quando o anterior acabou de bloquear por *Page Fault* ou E/S), contabiliza-se uma troca de contexto e consomem-se `context_switch_overhead` ticks marcados com `is_context_switch = true` (CPU não-útil, cor vermelha no Gantt).
7. **Execução de Instrução / Tratamento de Page Fault (Passo 7):** o processo `Running` executa 1 tick de CPU ou acessa a MMU (`translate`). Em caso de *Page Fault*, transita para `Blocked`, aloca/substitui quadro físico (`handle_page_fault`) e agenda retorno para `t + disk_cost`.
8. **Avaliação de Fim de Tick e Snapshot (Passos 8–9):** atualiza contadores de quantum/`vruntime`, acumula `blocked_ticks` para processos bloqueados e grava o `TickSnapshot` imutável do tick $t$.
