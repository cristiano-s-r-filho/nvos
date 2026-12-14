# `nvos` — Simulador Determinístico de Escalonamento e Sistemas Operacionais (C++23 + Svelte)

Simulador discreto e 100% determinístico de **Escalonamento de Processos e Gerência de Memória Virtual**, desenvolvido em **C++23** (núcleo, subsistemas, CLI e testes automatizados com Catch2) e **Svelte 4 + TypeScript + Vite** (painel visual interativo com Gráfico de Gantt vetorial, modo passo-a-passo e comparativo quantitativo).

Projeto desenvolvido para a disciplina de **Sistemas Operacionais (UFBA)** atendendo integralmente à especificação oficial em [`docs/trabalho_final.pdf`](docs/trabalho_final.pdf), incluindo o **módulo bônus completo de Memória Virtual**.

---

## Sumário de Funcionalidades

* **9 Algoritmos de Escalonamento de CPU** (todos os 7 obrigatórios + 2 extras):
  1. **FCFS / FIFO** (*First-Come, First-Served* — não preemptivo)
  2. **SJF** (*Shortest Job First* — não preemptivo)
  3. **Round-Robin** (preemptivo por quantum fixo configurável)
  4. **Prioridades Tradicional** (preemptivo; menor inteiro = maior prioridade, `1 = máxima`)
  5. **EDF** (*Earliest Deadline First* — preemptivo pelo menor deadline absoluto)
  6. **CFS-Sim** (*Completely Fair Scheduler Simplificado* — justiça proporcional por `vruntime`)
  7. **Autoral (`ADAPT-OS`)** (heurística multi-critério com *slack*, *burst*, prioridade, *aging* e histerese adaptativa à sobrecarga de contexto)
  8. **SRTF** (*Shortest Remaining Time First* — extra, versão preemptiva do SJF)
  9. **MLFQ** (*Multi-Level Feedback Queue* — extra, múltiplas filas com *priority boost* anti-inanição)
* **Módulo Bônus de Memória Virtual e Subsistema de E/S**:
  * **Software TLB** totalmente associativa com substituição LRU.
  * **Tabela de Páginas Hierárquica de 2 Níveis** (Diretório + Tabelas de 4 KB).
  * **3 Políticas de Substituição de Páginas**: `Clock` (*Second-Chance*), `LRU` e `FIFO`.
  * **3 Alocadores Físicos de Heap**: `First-Fit`, `Best-Fit` e `Buddy Allocator`.
  * **Sorteio Determinístico de Páginas**: controlado por `seed` via `std::mt19937_64` padrão ISO C++ (reprodutível bit-a-bit entre Linux, macOS e Windows) e bloqueio real por `custo_disco` ticks em *Page Fault*.
* **Visualização Completa (Web UI & CLI)**:
  * **Gráfico de Gantt SVG** seguindo rigorosamente a legenda do PDF (**verde** = execução, **vermelho** = sobrecarga de contexto, **cinza** = execução com deadline estourado, **linha vertical tracejada** = deadline absoluto, além de **laranja** = bloqueado em VM/E/S e **azul claro** = fila de prontos).
  * **Modo Passo-a-Passo (VCR)**: controles *Início / Passo ◀ / Play-Pause / Passo ▶ / Fim*, cursor de inspeção tick-a-tick e seletor de *delay* (`60 ms` a `600 ms`), além de `--delay <ms>` na CLI.
  * **Exportação direta** do Gráfico de Gantt em **SVG** e **PNG 2x** (alta resolução para relatórios) e métricas completas em **JSON**.
  * **Aba Comparativa**: executa o mesmo cenário nos 9 escalonadores simultaneamente e destaca os melhores indicadores.

---

## Arquitetura do Repositório

```text
nvos/
├── apps/
│   ├── cli/                 # Binário C++23 `nvos` (execução headless, Gantt ANSI, telemetria JSON)
│   └── web/                 # Dashboard interativo Svelte 4 + TypeScript + Vite
├── libs/
│   ├── core/                # Primitivos: Tick, Clock, Pid, Arena geracional, PCB (Tanenbaum)
│   ├── cpu/                 # Contrato `Scheduler` e implementações dos 9 escalonadores
│   ├── mem/                 # MMU, Software TLB, Page Table 2 níveis, Clock/LRU/FIFO, Heap/Buddy
│   ├── fs/                  # Sistema de arquivos simulado baseado em Inodes
│   ├── io/                  # Controlador de disco virtual DMA com latência de seek/rotação
│   ├── scenario/            # Parser declarativo JSON (formato oficial do PDF) e TOML
│   ├── trace/               # Exportador estruturado de snapshots de execução
│   └── kernel/              # Motor discreto Two-Phase Commit, sobrecarga de contexto e métricas
├── data/scenarios/          # Cenários públicos do PDF (`pdf_*.json`) e cargas extras (`.toml`)
├── docs/                    # Especificação (`trabalho_final.pdf`), arquitetura e análise comparativa
└── scripts/                 # Utilitários Bash (`.sh` Linux/macOS) e PowerShell (`.ps1` Windows)
```

### Ciclo Determinístico *Two-Phase Commit* e Regras do Kernel

A cada tick discreto $[t, t + 1)$, o `Kernel` executa duas fases estritamente ordenadas:
1. **Fase 1 (Coleta Passiva de Hardware):** coleta interrupções de conclusão de transferências DMA.
2. **Fase 2 (Arbitragem Canônica e Mutação):**
   * Enfileira chegadas (`chegada == t`) e processos desbloqueados de `Sleep`, DMA e *Page Swap* (`ready_at <= t`).
   * Resolve expirações de quantum da fronteira $t - 1 \to t$ **após** as novas chegadas (garantindo ordem FIFO justa em empates de fronteira e evitando falsas preempções caso a fila de prontos esteja vazia).
   * Avalia preempção imediata na chegada (`Priority`, `EDF`, `SRTF`, `CFS-Sim`, `Autoral`).
   * Despacha o próximo processo; se houver troca entre processos distintos (incluindo após bloqueio por *Page Fault*/E/S), aplica `sobrecarga_contexto` ticks de CPU não-útil (vermelho no Gantt).
   * Executa 1 unidade da fita do processo ativo e registra um `TickSnapshot` completo.

---

## Formulação Matemática dos Algoritmos Avançados

### 1. `CFS-Sim` (*Completely Fair Scheduler Simplificado*)
Cada processo mantém um tempo virtual acumulado `vruntime`:
* Na chegada no instante $t$: $\text{vruntime}_i = t$.
* A cada fatia $\Delta t = 1\text{ u.t.}$ consumida na CPU:
  $$\text{vruntime}_i \leftarrow \text{vruntime}_i + \Delta t \times w(p_i), \qquad w(p_i) = 1.25^{(p_i - 1)}$$
* O escalonador seleciona sempre o processo pronto de **menor `vruntime`** (desempate por menor PID), preemptando o processo atual assim que outro processo pronto apresentar `vruntime` estritamente menor — sem quantum fixo.

### 2. `Autoral (ADAPT-OS)` (*Adaptive Deadline, Aging & Burst Heuristic*)
Inspirado em funções de avaliação heurística multi-critério com adaptação ao custo de troca de contexto, atribui a cada processo $p$ no instante $t$ um custo de urgência (menor score = maior prioridade de despacho):

$$\text{score}(p, t) = 2.5 \cdot \text{slack}(p, t) + 1.2 \cdot \text{rem}(p) + 3.0 \cdot \text{prio}(p) - 1.5 \cdot \text{wait\_age}(p, t)$$

onde $\text{slack}(p, t) = \text{deadline}(p) - t - \text{rem}(p)$ (ou constante neutra $50.0$ quando não há deadline). Para evitar *thrashing* quando `sobrecarga_contexto` ($c_{\text{ctx}}$) aumenta, aplica uma **banda de histerese adaptativa**:

$$H(c_{\text{ctx}}) = 2.0 + 3.5 \cdot c_{\text{ctx}}$$

Só ocorre preempção se $\text{score}(p_{\text{candidato}}, t) + H(c_{\text{ctx}}) < \text{score}(p_{\text{ativo}}, t)$.

### 3. Métricas Individuais e Globais
Para cada processo concluído:
* $\text{Turnaround} = \text{Término} - \text{Chegada} = \text{Execução} + \text{Espera}_{\text{fila}} + \text{Bloqueado}_{\text{VM/ES}}$
* Quando não há bloqueio de Memória Virtual ou E/S ($\text{Bloqueado} = 0$), reduz-se exatamente à expressão do PDF: $\text{Espera} = \text{Turnaround} - \text{Execução}$.
* Estouro de deadline: marcado como `ESTOURADO` (`MISS`) se $\text{Término} > \text{Deadline}$.

---

## Como Compilar, Testar e Executar

### Pré-requisitos
* **Compilador C++23**: GCC 13+, Clang 17+ ou MSVC (Visual Studio 2022)
* **CMake**: 3.24 ou superior
* **Node.js**: 18+ e `npm` (para a interface gráfica Web em `apps/web`)

### Linux e macOS

```bash
# 1. Compilar o simulador e os testes (gera build/apps/cli/nvos)
./scripts/build.sh

# 2. Executar toda a suíte de testes CTest (+ validação TypeScript/Vite opcional com --web)
./scripts/test.sh --web

# 3. Subir a interface Web interativa em http://localhost:5173
./scripts/dev-web.sh

# 4. Comparar todos os 9 algoritmos em um cenário do PDF via terminal
./scripts/compare.sh data/scenarios/pdf_caso_base.json
```

> Alternativamente via CMake Presets:
> ```bash
> cmake --preset default && cmake --build --preset default && ctest --preset default
> ```

### Windows (PowerShell)

```powershell
# 1. Compilar (Visual Studio 2022 x64) e rodar testes CTest + Web
.\scripts\build.ps1
.\scripts\test.ps1 -Web

# 2. Subir a interface Web interativa em http://localhost:5173
.\scripts\dev-web.ps1

# 3. Comparar todos os 9 algoritmos no Caso Base do PDF
.\scripts\compare.ps1 -Scenario data\scenarios\pdf_caso_base.json
```

---

## Uso Direto da Linha de Comando (CLI)

```bash
# Executar o Caso Base do PDF com CFS-Sim exibindo tabela completa e Gantt colorido
./build/apps/cli/nvos run data/scenarios/pdf_caso_base.json --scheduler CFS-Sim --timeline

# Executar o Caso com Memória Virtual em modo passo-a-passo animado (delay de 150 ms)
./build/apps/cli/nvos run data/scenarios/pdf_caso_vm.json \
  --scheduler EDF --memory LRU --disk-cost 3 --seed 42 --delay 150 --timeline --memory-history

# Exportar telemetria completa (métricas, timeline tick-a-tick e histórico da MMU/TLB) em JSON
./build/apps/cli/nvos run data/scenarios/pdf_caso_base.json --scheduler Autoral --json
```

---

## Cenários Públicos e Documentação Complementar

* [`data/scenarios/pdf_caso_base.json`](data/scenarios/pdf_caso_base.json) — Caso Base oficial da página 4 do PDF (`quantum=2, sobrecarga=1`).
* [`data/scenarios/pdf_caso_ociosidade.json`](data/scenarios/pdf_caso_ociosidade.json) — Caso com chegadas espaçadas validando avanço de CPU ociosa.
* [`data/scenarios/pdf_caso_vm.json`](data/scenarios/pdf_caso_vm.json) — Caso Bônus com Memória Virtual (`num_paginas`, `custo_disco=3`, `seed=42`).
* [`docs/analise_comparativa_pdf.md`](docs/analise_comparativa_pdf.md) — **Gantts esperados, tabelas completas e análise quantitativa dos 3 Testes Públicos do PDF** para todos os escalonadores e políticas de substituição de páginas.
* [`docs/arquitetura_atual_cpp23_svelte.md`](docs/arquitetura_atual_cpp23_svelte.md) — Documento arquitetural consolidado da implementação atual C++23 + Svelte/Vite.
