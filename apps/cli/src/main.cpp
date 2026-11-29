#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <iomanip>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "nvos/core/tick.hpp"
#include "nvos/cpu/fcfs.hpp"
#include "nvos/cpu/mlfq.hpp"
#include "nvos/cpu/round_robin.hpp"
#include "nvos/cpu/sjf.hpp"
#include "nvos/fs/fs.hpp"
#include "nvos/io/disk_controller.hpp"
#include "nvos/kernel/kernel.hpp"
#include "nvos/mem/system_memory.hpp"
#include "nvos/scenario/parser.hpp"
#include "nvos/trace/trace.hpp"
#include <nlohmann/json.hpp>

namespace {

void print_banner() {
  std::cout << "\033[1;36m"
            << "=================================================================\n"
            << "   nvos - Deterministic Discrete-Event OS Simulator (C++23)      \n"
            << "=================================================================\n"
            << "\033[0m";
}

void print_help() {
  print_banner();
  std::cout << "Usage:\n"
            << "  nvos run <scenario.toml> [options]\n"
            << "  nvos list-algorithms\n"
            << "  nvos help\n\n"
            << "Options:\n"
            << "  --scheduler <name>   Override CPU scheduler (FCFS, RoundRobin, SJF, SRTF, MLFQ)\n"
            << "  --quantum <N>        Time quantum for RoundRobin / MLFQ (default: 4)\n"
            << "  --memory <policy>    Override page replacement policy (Clock, LRU, FIFO)\n"
            << "  --ticks <N>          Maximum simulation ticks (default: 1000)\n"
            << "  --verbose, -v        Print tick-by-tick event logs\n"
            << "  --timeline           Display ASCII execution Gantt timeline\n"
            << "  --memory-history     Display detailed table of memory & page accesses\n"
            << "  --json               Export telemetry and metrics as JSON\n"
            << "  --help, -h           Show this help message\n";
}

void list_algorithms() {
  print_banner();
  std::cout << "\033[1;33mAvailable CPU Schedulers:\033[0m\n"
            << "  * FCFS        - First-Come, First-Served (non-preemptive)\n"
            << "  * RoundRobin  - Round Robin with configurable quantum\n"
            << "  * SJF         - Shortest Job First (non-preemptive)\n"
            << "  * SRTF        - Shortest Remaining Time First (preemptive)\n"
            << "  * MLFQ        - Multi-Level Feedback Queue with periodic starvation boost\n\n"
            << "\033[1;33mAvailable Memory Management Policies:\033[0m\n"
            << "  * Clock       - Second-Chance Clock page replacement\n"
            << "  * LRU         - Least Recently Used page replacement\n"
            << "  * FIFO        - First-In, First-Out page replacement\n"
            << "  * First-Fit   - Contiguous physical heap allocation\n"
            << "  * Best-Fit    - Contiguous physical heap allocation\n"
            << "  * Buddy       - Power-of-two recursive buddy allocator\n\n"
            << "\033[1;33mStorage & I/O Subsystem:\033[0m\n"
            << "  * Inode-FS    - Unix-style Inode FileSystem (Superblock, Bitmaps, Inodes)\n"
            << "  * Virtual-DMA - Virtual Disk Controller with Seek + Rotational latency modeling\n";
}

void render_ascii_timeline(const std::vector<nvos::kernel::TickSnapshot>& history, std::size_t max_ticks = 80) {
  if (history.empty()) return;

  std::cout << "\n\033[1;35m--- Execution Timeline (ASCII Gantt) ---\033[0m\n";
  std::size_t count = std::min(history.size(), max_ticks);

  std::cout << "Tick:  ";
  for (std::size_t i = 0; i < count; ++i) {
    if (i % 10 == 0) {
      std::cout << (i / 10);
    } else {
      std::cout << " ";
    }
  }
  std::cout << "\n       ";
  for (std::size_t i = 0; i < count; ++i) {
    std::cout << (i % 10);
  }
  std::cout << "\nCPU:   ";
  for (std::size_t i = 0; i < count; ++i) {
    if (history[i].running_pid.has_value()) {
      std::uint32_t p = history[i].running_pid->value;
      std::cout << "\033[1;32m" << (p < 10 ? std::to_string(p) : "#") << "\033[0m";
    } else {
      std::cout << "\033[90m.\033[0m";
    }
  }
  std::cout << "\n";
}

void render_memory_access_history(const std::vector<nvos::mem::MemoryAccessRecord>& history) {
  std::cout << "\n\033[1;33m--- Memory & Page Access History (Telemetry Log) ---\033[0m\n";
  if (history.empty()) {
    std::cout << "No memory address translations were requested in this scenario.\n";
    return;
  }

  std::cout << std::left
            << std::setw(8)  << "Tick"
            << std::setw(6)  << "PID"
            << std::setw(14) << "Virtual Addr"
            << std::setw(10) << "VPN"
            << std::setw(10) << "TLB Hit?"
            << std::setw(11) << "Page Hit?"
            << std::setw(8)  << "Frame"
            << "Details\n";
  std::cout << std::string(85, '-') << "\n";

  for (const auto& rec : history) {
    std::string vaddr_str = "0x" + std::format("{:08X}", rec.virtual_addr.value);
    std::string vpn_str = "0x" + std::format("{:05X}", rec.vpn);
    std::string frame_str = rec.page_hit ? std::to_string(rec.frame.value) : "-";
    std::string tlb_badge = rec.tlb_hit ? "\033[1;32mHIT  \033[0m" : "\033[1;31mMISS \033[0m";
    std::string page_badge = rec.page_hit ? "\033[1;32mHIT  \033[0m" : "\033[1;31mFAULT\033[0m";

    std::cout << std::left
              << std::setw(8)  << rec.tick.value
              << std::setw(6)  << rec.pid.value
              << std::setw(14) << vaddr_str
              << std::setw(10) << vpn_str
              << tlb_badge << "    "
              << page_badge << "   "
              << std::setw(8)  << frame_str
              << rec.details << "\n";
  }
}

}  // namespace

int main(int argc, char* argv[]) {
  if (argc < 2) {
    print_help();
    return 1;
  }

  std::string_view command = argv[1];
  if (command == "help" || command == "--help" || command == "-h") {
    print_help();
    return 0;
  }
  if (command == "list-algorithms") {
    list_algorithms();
    return 0;
  }

  std::string scenario_file;
  std::string opt_scheduler;
  std::string opt_memory;
  std::optional<std::uint32_t> opt_quantum;
  std::optional<std::uint64_t> opt_ticks;
  bool verbose = false;
  bool timeline = false;
  bool show_memory_history = false;
  bool json_output = false;

  int arg_start = 1;
  if (command == "run") {
    arg_start = 2;
    if (argc < 3) {
      std::cerr << "\033[1;31mError: Missing scenario file for 'run'\033[0m\n";
      return 1;
    }
    scenario_file = argv[2];
    arg_start = 3;
  } else if (!command.starts_with("-")) {
    scenario_file = argv[1];
    arg_start = 2;
  }

  for (int i = arg_start; i < argc; ++i) {
    std::string_view arg = argv[i];
    if (arg == "--scheduler" && i + 1 < argc) {
      opt_scheduler = argv[++i];
    } else if (arg == "--quantum" && i + 1 < argc) {
      opt_quantum = static_cast<std::uint32_t>(std::stoul(argv[++i]));
    } else if (arg == "--memory" && i + 1 < argc) {
      opt_memory = argv[++i];
    } else if (arg == "--ticks" && i + 1 < argc) {
      opt_ticks = static_cast<std::uint64_t>(std::stoull(argv[++i]));
    } else if (arg == "--verbose" || arg == "-v") {
      verbose = true;
    } else if (arg == "--timeline") {
      timeline = true;
    } else if (arg == "--memory-history" || arg == "--mem-history") {
      show_memory_history = true;
    } else if (arg == "--json") {
      json_output = true;
    }
  }

  if (scenario_file.empty()) {
    std::cerr << "\033[1;31mError: No scenario file specified.\033[0m\n";
    return 1;
  }

  // 1. Carrega cenário
  auto scenario_res = nvos::scenario::ScenarioParser::from_file(scenario_file);
  if (!scenario_res.has_value()) {
    std::cerr << "\033[1;31mFailed to load scenario: " << scenario_res.error().message << "\033[0m\n";
    return 1;
  }
  auto cfg = *scenario_res;

  // Aplica overrides de linha de comando
  if (!opt_scheduler.empty()) cfg.scheduler = opt_scheduler;
  if (opt_quantum.has_value()) cfg.quantum = *opt_quantum;
  if (!opt_memory.empty()) cfg.memory_policy = opt_memory;
  if (opt_ticks.has_value()) cfg.max_ticks = nvos::core::Tick{*opt_ticks};

  if (!json_output) {
    print_banner();
    std::cout << "\033[1;32mScenario:\033[0m " << cfg.name << " (" << scenario_file << ")\n"
              << "\033[1;32mAlgorithms In Scope:\033[0m\n"
              << "  - CPU Scheduler:        " << cfg.scheduler << " (Quantum: " << cfg.quantum << ")\n"
              << "  - Page Replacement:     " << cfg.memory_policy << " (Frames: " << cfg.total_frames << ", TLB: " << cfg.tlb_capacity << ")\n"
              << "  - Physical Allocator:   First-Fit Contiguous Heap\n"
              << "  - Storage Engine:       Unix-Style Inode FileSystem + DMA Disk Controller\n"
              << "\033[1;32mProcesses:\033[0m " << cfg.processes.size() << "\n\n";
  }

  // 2. Instancia Escalonador
  std::unique_ptr<nvos::cpu::Scheduler> sched;
  if (cfg.scheduler == "FCFS") {
    sched = std::make_unique<nvos::cpu::FcfsScheduler>();
  } else if (cfg.scheduler == "SJF") {
    sched = std::make_unique<nvos::cpu::SjfScheduler>(false);
  } else if (cfg.scheduler == "SRTF") {
    sched = std::make_unique<nvos::cpu::SjfScheduler>(true);
  } else if (cfg.scheduler == "MLFQ") {
    sched = std::make_unique<nvos::cpu::MlfqScheduler>();
  } else {
    sched = std::make_unique<nvos::cpu::RoundRobinScheduler>(cfg.quantum);
  }

  // 3. Instancia Memória
  nvos::mem::SystemMemoryManager::Config mem_cfg;
  mem_cfg.tlb_capacity = cfg.tlb_capacity;
  mem_cfg.total_frames = cfg.total_frames;
  if (cfg.memory_policy == "FIFO") {
    mem_cfg.replacement_policy = nvos::mem::ReplacementPolicyKind::Fifo;
  } else if (cfg.memory_policy == "LRU") {
    mem_cfg.replacement_policy = nvos::mem::ReplacementPolicyKind::Lru;
  } else {
    mem_cfg.replacement_policy = nvos::mem::ReplacementPolicyKind::Clock;
  }
  auto mem = std::make_unique<nvos::mem::SystemMemoryManager>(mem_cfg);

  // 4. Instancia Sistema de Ficheiros e Controlador de Disco
  auto fs = std::make_unique<nvos::fs::MockInodeFileSystem>();
  auto disk = std::make_unique<nvos::io::VirtualDiskController>();

  // 5. Cria Kernel
  nvos::kernel::Kernel kernel(std::move(sched), std::move(mem), std::move(fs), std::move(disk));

  for (const auto& proc : cfg.processes) {
    kernel.spawn_process(proc.name, proc.arrival, proc.priority, proc.tape);
  }

  // 6. Execução do Loop Determinístico
  auto start_wall = std::chrono::high_resolution_clock::now();

  while (kernel.current_tick() < cfg.max_ticks && kernel.is_running()) {
    auto ok = kernel.step_tick();
    if (!ok.has_value()) {
      std::cerr << "\033[1;31m[KERNEL PANIC in " << ok.error().subsystem
                << "]: " << ok.error().reason << "\033[0m\n";
      return 2;
    }

    if (verbose && !json_output) {
      const auto* snap = kernel.latest_snapshot();
      if (snap) {
        std::cout << "[Tick " << std::setw(4) << snap->tick.value << "] ";
        if (snap->running_pid.has_value()) {
          std::cout << "Running: PID " << snap->running_pid->value << " | ";
        } else {
          std::cout << "CPU IDLE | ";
        }
        for (const auto& ev : snap->events) {
          std::cout << ev << "; ";
        }
        std::cout << "\n";
      }
    }
  }

  auto end_wall = std::chrono::high_resolution_clock::now();
  auto wall_ms = std::chrono::duration_cast<std::chrono::milliseconds>(end_wall - start_wall).count();

  auto metrics = kernel.compute_metrics();
  const auto& mem_history = kernel.memory().access_history();

  // 7. Saída dos Resultados
  if (json_output) {
    nlohmann::json root;
    root["scenario"] = cfg.name;
    root["algorithms"] = {
        {"cpu_scheduler", metrics.scheduler_name},
        {"page_replacement_policy", metrics.page_replacement_policy},
        {"heap_allocator", metrics.heap_allocator},
        {"storage_engine", "Unix-Style Inode FileSystem + DMA Disk Controller"},
    };
    root["total_ticks"] = metrics.total_ticks;
    root["wall_time_ms"] = wall_ms;
    root["cpu_busy_ticks"] = metrics.cpu_busy_ticks;
    root["cpu_utilization"] = metrics.cpu_utilization;
    root["processes_completed"] = metrics.processes_completed;
    root["avg_turnaround_time"] = metrics.avg_turnaround_time;
    root["avg_waiting_time"] = metrics.avg_waiting_time;

    nlohmann::json mem_json;
    mem_json["page_accesses"] = metrics.page_accesses;
    mem_json["page_hits"] = metrics.page_hits;
    mem_json["page_hit_ratio"] = metrics.page_hit_ratio;
    mem_json["page_faults"] = metrics.total_page_faults;
    mem_json["tlb_hits"] = metrics.tlb_hits;
    mem_json["tlb_misses"] = metrics.tlb_misses;
    mem_json["tlb_hit_ratio"] = metrics.tlb_hit_ratio;

    nlohmann::json hist_arr = nlohmann::json::array();
    for (const auto& rec : mem_history) {
      nlohmann::json item;
      item["tick"] = rec.tick.value;
      item["pid"] = rec.pid.value;
      item["virtual_address"] = rec.virtual_addr.value;
      item["vpn"] = rec.vpn;
      item["tlb_hit"] = rec.tlb_hit;
      item["page_hit"] = rec.page_hit;
      item["frame"] = rec.frame.value;
      item["details"] = rec.details;
      hist_arr.push_back(item);
    }
    mem_json["access_history"] = hist_arr;
    root["memory_telemetry"] = mem_json;

    std::cout << root.dump(2) << "\n";
  } else {
    std::cout << "\n\033[1;32m=================================================================\n"
              << "                   SIMULATION EXECUTION REPORT                   \n"
              << "=================================================================\033[0m\n";

    std::cout << "\033[1;34m[Active Algorithms]\033[0m\n"
              << std::left
              << std::setw(30) << "  CPU Scheduler:" << metrics.scheduler_name << "\n"
              << std::setw(30) << "  Page Replacement Policy:" << metrics.page_replacement_policy << "\n"
              << std::setw(30) << "  Physical Heap Allocator:" << metrics.heap_allocator << "\n"
              << std::setw(30) << "  Storage Engine:" << "Unix Inode FS + DMA Virtual Controller\n\n";

    std::cout << "\033[1;34m[CPU & Scheduling Performance]\033[0m\n"
              << std::left
              << std::setw(30) << "  Final Status:" << (kernel.is_running() ? "Max Ticks Reached" : "Completed Normally") << "\n"
              << std::setw(30) << "  Total Virtual Ticks:" << metrics.total_ticks << " ticks\n"
              << std::setw(30) << "  Wall-Clock Duration:" << wall_ms << " ms\n"
              << std::setw(30) << "  CPU Busy Ticks:" << metrics.cpu_busy_ticks << " ticks\n"
              << std::setw(30) << "  CPU Utilization:" << std::fixed << std::setprecision(2) << (metrics.cpu_utilization * 100.0) << "%\n"
              << std::setw(30) << "  Completed Processes:" << metrics.processes_completed << " / " << cfg.processes.size() << "\n"
              << std::setw(30) << "  Avg Turnaround Time:" << std::fixed << std::setprecision(2) << metrics.avg_turnaround_time << " ticks\n"
              << std::setw(30) << "  Avg Waiting Time:" << std::fixed << std::setprecision(2) << metrics.avg_waiting_time << " ticks\n\n";

    std::cout << "\033[1;34m[Memory & Cache Hierarchy Telemetry]\033[0m\n"
              << std::left
              << std::setw(30) << "  Total Page Accesses:" << metrics.page_accesses << "\n"
              << std::setw(30) << "  Page Hits (RAM Res.):" << metrics.page_hits << "\n"
              << std::setw(30) << "  Page Hit Ratio:" << std::fixed << std::setprecision(2) << (metrics.page_hit_ratio * 100.0) << "%\n"
              << std::setw(30) << "  Page Faults (Misses):" << metrics.total_page_faults << "\n"
              << std::setw(30) << "  Cache/TLB Hits:" << metrics.tlb_hits << "\n"
              << std::setw(30) << "  Cache/TLB Misses:" << metrics.tlb_misses << "\n"
              << std::setw(30) << "  TLB Hit Ratio:" << std::fixed << std::setprecision(2) << (metrics.tlb_hit_ratio * 100.0) << "%\n\n";

    std::cout << "\033[1;34m[Storage & DMA Disk I/O]\033[0m\n"
              << std::left
              << std::setw(30) << "  Total Disk Transfers:" << metrics.disk_transfers << "\n"
              << std::setw(30) << "  Total Sectors Read:" << metrics.sectors_read << "\n"
              << std::setw(30) << "  Total Sectors Written:" << metrics.sectors_written << "\n";

    if (timeline || verbose) {
      render_ascii_timeline(kernel.history());
    }

    if (show_memory_history || verbose) {
      render_memory_access_history(mem_history);
    }
  }

  return 0;
}
