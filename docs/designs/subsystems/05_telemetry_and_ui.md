# Subsystem Specification 05: Telemetry, Svelte WebAssembly UI & Terminal Dashboard

* **Modules:** `nvos-trace` / `nvos-tui` / `apps/web` (Svelte Wasm Dashboard)
* **Parent Architecture:** [nvos_simulator.md](../nvos_simulator.md)
* **Status:** Approved Specification (Revised for C++23 / Emscripten WebAssembly & Svelte)

---

## 1. Executive Responsibilities

1. **Bounded Telemetry Ring Buffer (`nvos-trace`):** Maintains the last $N = 1000$ full simulation state snapshots in memory (~10–20 MB RAM footprint), enabling instantaneous time-travel stepping without complex inverse mutation logs.
2. **WebAssembly Simulation Core (`apps/web` C++ Wasm Target):** Compiles the exact same deterministic C++23 kernel and subsystems into a portable `.wasm` binary via Emscripten (`em++`), communicating through Embind RPC bindings with zero native server overhead.
3. **Static Client-Side Web Application (Svelte + TypeScript):** A 100% static Single-Page Application (SPA) built with **Svelte** (`@sveltejs/adapter-static` / Vite). Operates completely client-side in the user's browser, deployed to GitHub Pages or static CDNs with zero Node.js runtime required at runtime.
4. **Three Dedicated Educational Views:**
   * **`home/` (`/`)**: Pedagogical onboarding, conceptual OS primers, interactive architecture explorer, and 1-click curated scenario catalog.
   * **`simulator/` (`/simulator`)**: Interactive live cockpit with VCR time-scrubbing controls, reactive SVG Gantt chart, 2D physical frame memory grid with Clock hand visualizer, and DMA disk controller status.
   * **`runs/` (`/runs`)**: Persistent experiment laboratory backed by browser `IndexedDB`, side-by-side comparative benchmarking (e.g. MLFQ vs. RR vs. FCFS; Clock vs. LRU page faults), and Perfetto/JSON trace export.
5. **Terminal User Interface (`nvos-tui`):** Complementary high-density split-pane terminal dashboard for headless and SSH workflows.

---

## 2. Telemetry Pipeline & WebAssembly Architecture

```mermaid
graph TD
    subgraph Browser_Runtime["Browser Client (100% Client-Side Static SPA)"]
        subgraph Wasm_Engine["WebAssembly Sandbox (Emscripten / Embind)"]
            Kernel["nvos::kernel::Kernel (C++23)"] --> Ring["Sliding Ring Buffer (1000 Snapshots)"]
            Kernel --> MemMgr["nvos::mem::SystemMemoryManager"]
            Kernel --> DiskCtrl["nvos::io::VirtualDiskController"]
            Kernel --> Sched["nvos::cpu::Scheduler (RR, MLFQ, SJF)"]
        end

        subgraph Svelte_App["Svelte Static Application (TypeScript + Runes)"]
            Store["Simulation Controller & Wasm Store"] <-->|Embind Direct Call| Kernel
            Store --> HomeView["home/ (Conceptual Hub & Catalog)"]
            Store --> SimView["simulator/ (Live Cockpit & Gantt Chart)"]
            Store --> RunsView["runs/ (IndexedDB Repository & Benchmarks)"]
        end
    end
```

### Pedagogical & Engineering Advantages of Static Svelte + Wasm
1. **Zero Server / Zero Host Dependency:** The compiled simulator runs entirely within browser WebAssembly memory. There is no backend server to maintain, zero WebSocket latency, and no host process installation required for students.
2. **Svelte's Fine-Grained Reactivity:** Svelte's reactive model (`$state`, `$derived`, `$effect`) updates DOM and SVG elements directly without Virtual DOM diffing overhead, sustaining 60 FPS smooth scrubbing across multi-thousand tick timelines.
3. **Persistent Local Runs:** All completed simulation runs are saved into browser `IndexedDB`, allowing offline experimentation, historical comparison, and regression tracking.

---

## 3. Emscripten & Embind Interface (`apps/web/src/bindings.cpp`)

The C++ core is exposed to TypeScript using Emscripten's `Embind`:

```cpp
#include <emscripten/bind.h>
#include "nvos/kernel/kernel.hpp"
#include "nvos/scenario/parser.hpp"

using namespace emscripten;

EMSCRIPTEN_BINDINGS(nvos_wasm) {
  // Snapshot serialization helpers
  value_object<nvos::kernel::ProcessSnapshot>("ProcessSnapshot")
      .field("pid", &nvos::kernel::ProcessSnapshot::pid)
      .field("name", &nvos::kernel::ProcessSnapshot::name)
      .field("cpuTime", &nvos::kernel::ProcessSnapshot::cpu_time);

  // Kernel binding
  class_<nvos::kernel::Kernel>("Kernel")
      .constructor<std::unique_ptr<nvos::cpu::Scheduler>,
                   std::unique_ptr<nvos::mem::MemoryManager>,
                   std::unique_ptr<nvos::fs::FileSystem>,
                   std::unique_ptr<nvos::io::VirtualDiskController>>()
      .function("stepTick", &nvos::kernel::Kernel::step_tick)
      .function("runUntil", &nvos::kernel::Kernel::run_until)
      .function("currentTick", &nvos::kernel::Kernel::current_tick)
      .function("isRunning", &nvos::kernel::Kernel::is_running)
      .function("computeMetrics", &nvos::kernel::Kernel::compute_metrics);

  // Scenario Parser
  function("parseScenario", &nvos::scenario::ScenarioParser::from_string);
}
```

---

## 4. Tri-Page Svelte Static Architecture

### 4.1. Page 1: `home/` (`/`) — Pedagogical Hub & Scenario Catalog
* **Concept Primer Modules:**
  * **CPU Scheduling Interactive Cards:** Visual diagrams demonstrating Preemption, Quantum Expiration, Priority Demotion in MLFQ, and Convoy Effect in FCFS.
  * **Memory Hierarchy Guide:** Walkthrough of Virtual Address decoding (10-bit Dir, 10-bit Table, 12-bit Offset), TLB caching, and Clock second-chance bit flipping.
  * **Discrete-Event Simulation Primer:** Explains why virtual ticks eliminate non-deterministic host OS jitter.
* **Curated 1-Click Scenario Gallery:**
  * *CPU Heavy Interleaved Workload* (RR quantum sensitivity).
  * *MLFQ Dynamic Aging & Starvation Boost* (Interactive I/O vs. compute-heavy matrix calc).
  * *Virtual Paging Thrashing* (Clock vs. LRU under 4-frame physical constraints).
  * *Concurrent Disk DMA Transfers* (Inode allocation and cylinder seek latencies).
* **Custom Scenario Studio:** Built-in Monaco/Ace TOML editor with live syntax validation and instant launch into `/simulator`.

---

### 4.2. Page 2: `simulator/` (`/simulator`) — Interactive Live Cockpit
The central simulation workspace offering complete temporal control:

```text
+----------------------------------------------------------------------------------------------------+
|  nvos Simulator Cockpit   [Play] [Pause] [Step >] [Reset]  Speed: [====|====] 60 Hz   Tick: 000142 |
+----------------------------------------------------------------------------------------------------+
|  SVG Interactive Gantt Timeline (Scrubbable, Zoomable)                                            |
|  PID 1 [compute_alpha]  [████████ Ready ][████ Running 3/5 ][░░░░ Blocked Disk DMA               ] |
|  PID 2 [mem_worker]     [████ Running ][░░░ Blocked PageFault ][██████ Running                   ] |
+--------------------------------------------------+-------------------------------------------------+
|  Dual-Layer Memory Visualizer                    |  Mock Inode Filesystem & DMA Disk Controller    |
|  TLB Cache: [VPN 0x401 -> Frame 2 (HIT)]         |  Disk Queue: [Read Sector 102 (Seek: Cyl 3)]    |
|  Physical Frames (Clock Replacement Hand: -> [2])|  DMA Latency Remaining: 4 ticks                 |
|  [F0: PID 2 (U:0)] [F1: PID 1 (U:1)]             |  Active Inodes: 4 / 128 (3.1%)                  |
|  [F2: PID 1 (U:1)] [F3: Free      ]              |  Total Sectors Read: 24 | Written: 8            |
+--------------------------------------------------+-------------------------------------------------+
|  Live Filtered Trace Log [All | Sched | Mem | IO]                                                  |
|  [Tick 000140] [SCHED] Preemption: PID 1 quantum exhausted -> returned to Ready queue             |
|  [Tick 000141] [MEM]   TLB Miss at 0x00801000 -> Page Table Hit -> Frame 0 touched                 |
|  [Tick 000142] [IO]    Disk DMA read transfer completed for PID 2 -> Blocked to Ready              |
+----------------------------------------------------------------------------------------------------+
```

* **Reactive SVG Gantt Chart:**
  * Horizontal time axis plotting discrete ticks ($T_0 \dots T_{\max}$).
  * Process lanes with state color tokens:
    * 🟩 **Running** (with real-time burst progress label: `Cpu(2/5)`).
    * 🟦 **Ready** (waiting in scheduler queue).
    * 🟧 **Blocked on Page Fault** (amber with swap disk icon).
    * 🟨 **Blocked on Disk DMA** (yellow with disk transfer icon).
    * 🟪 **Sleeping** (purple with timer countdown).
    * ⬛ **Terminated** (dark gray).
  * **Interactive Scrubbing Slider:** Dragging the cursor inspects historical snapshots from the $N = 1000$ ring buffer without rerunning.
* **Dual-Layer Memory Visualizer:**
  * **Physical Frame Matrix:** 2D interactive grid of physical memory frames displaying owner PID, valid bit, use bit (`U:0` / `U:1`), and the moving hand pointer of the **Second-Chance Clock** algorithm.
  * **TLB Hit/Miss Gauge:** Real-time percentage indicator and recent lookup slots.
  * **Contiguous Heap Blocks:** Visual bar showing allocated blocks, base addresses, and external fragmentation gaps.

---

### 4.3. Page 3: `runs/` (`/runs`) — Persistent Lab & Comparative Benchmarks
A dedicated scientific comparison and analysis laboratory:

* **Local Storage & IndexedDB Run Vault:**
  * Automatically archives completed simulation runs with timestamp, scenario name, and configuration parameters.
  * Categorizes runs by algorithmic tags: `[RoundRobin-Q3]`, `[MLFQ-Boost50]`, `[Clock-4Frames]`.
* **Side-by-Side Algorithmic Benchmark:**
  * Compare two or more runs executed on the same workload:
    * **Scheduler Comparison:** Overlay Gantt charts of **FCFS vs. Round Robin vs. MLFQ** to visually expose convoy effects and turnaround disparities.
    * **Memory Policy Comparison:** Plot cumulative **Page Fault Curves** comparing **Clock vs. LRU vs. FIFO** across memory pressure workloads.
  * Quantitative delta metrics: $\Delta\text{Turnaround}$, $\Delta\text{Wait Time}$, $\Delta\text{Page Faults}$.
* **Export & Telemetry Interoperability:**
  * **Perfetto / Chrome Tracing Export (`trace.json`)**: Download trace loadable in [ui.perfetto.dev](https://ui.perfetto.dev).
  * **JSON Telemetry Report**: Full telemetry report with memory access history.
  * **Shareable URL Hash**: Generates a shareable URL containing base64 scenario configuration for peer review and grading.

---

## 5. Implementation Roadmap for Svelte WebAssembly

1. **Phase 5.1: Emscripten CMake Target (`apps/web/CMakeLists.txt`)**
   * Configures `emcmake cmake` target generating `nvos.wasm` and `nvos.js` with `-s EXPORT_ES6=1 -s MODULARIZE=1`.
2. **Phase 5.2: Svelte Application Shell (`apps/web/frontend`)**
   * Initializes Vite + Svelte with `@sveltejs/adapter-static` for zero-server static deployment.
   * Configures client-side SPA routing (`/`, `/simulator`, `/runs`).
3. **Phase 5.3: Component Implementation**
   * `components/GanttChart.svelte`: Responsive SVG Gantt rendering with scrubbing.
   * `components/MemoryMatrix.svelte`: 2D physical frame canvas with Clock hand animation.
   * `components/BenchmarkComparison.svelte`: Side-by-side metric delta charts on `/runs`.
