#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "nvos/core/tick.hpp"
#include "nvos/cpu/autoral.hpp"
#include "nvos/cpu/cfs.hpp"
#include "nvos/cpu/edf.hpp"
#include "nvos/cpu/fcfs.hpp"
#include "nvos/cpu/mlfq.hpp"
#include "nvos/cpu/priority.hpp"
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

std::string to_lower(std::string_view sv) {
  std::string out(sv);
  std::transform(out.begin(), out.end(), out.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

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
            << "  nvos run <scenario.toml|scenario.json> [options]\n"
            << "  nvos list-algorithms\n"
            << "  nvos help\n\n"
            << "Options:\n"
            << "  --scheduler <name>   Override CPU scheduler (FCFS, RoundRobin, SJF, SRTF, MLFQ,\n"
            << "                       Priority, EDF, CFS-Sim, Autoral)\n"
            << "  --quantum <N>        Time quantum for RoundRobin / MLFQ (default: 4)\n"
            << "  --overhead <N>       Context switch overhead in ticks (default: 0)\n"
            << "  --disk-cost <N>      Disk latency in ticks on page fault (default: 5)\n"
            << "  --seed <N>           Deterministic PRNG seed for virtual memory page draws\n"
            << "  --delay <ms>         Step-by-step visual delay in ms between ticks\n"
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
            << "  * MLFQ        - Multi-Level Feedback Queue with periodic starvation boost\n"
            << "  * Priority    - Preemptive Static Priority (lower number = higher priority)\n"
            << "  * EDF         - Earliest Deadline First (preemptive)\n"
            << "  * CFS-Sim     - Completely Fair Scheduler (vruntime weighted by priority)\n"
            << "  * Autoral     - ADAPT-OS multi-criteria heuristic (slack + burst + priority + aging)\n\n"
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

std::unique_ptr<nvos::cpu::Scheduler> make_scheduler(std::string_view name,
                                                     std::uint32_t quantum,
                                                     std::uint32_t overhead) {
  std::string key = to_lower(name);
  if (key == "fcfs" || key == "fifo") {
    return std::make_unique<nvos::cpu::FcfsScheduler>();
  } else if (key == "sjf") {
    return std::make_unique<nvos::cpu::SjfScheduler>(false);
  } else if (key == "srtf") {
    return std::make_unique<nvos::cpu::SjfScheduler>(true);
  } else if (key == "mlfq") {
    return std::make_unique<nvos::cpu::MlfqScheduler>();
  } else if (key == "priority" || key == "prioridade" || key == "prioridades") {
    return std::make_unique<nvos::cpu::PriorityScheduler>();
  } else if (key == "edf") {
    return std::make_unique<nvos::cpu::EdfScheduler>();
  } else if (key == "cfs" || key == "cfs-sim" || key == "cfssim") {
    return std::make_unique<nvos::cpu::CfsScheduler>();
  } else if (key == "autoral" || key == "adapt-os" || key == "adaptos") {
    return std::make_unique<nvos::cpu::AutoralScheduler>(overhead);
  }
  return std::make_unique<nvos::cpu::RoundRobinScheduler>(quantum);
}

void render_ascii_timeline(const std::vector<nvos::kernel::TickSnapshot>& history,
                           const std::vector<nvos::kernel::Kernel::ProcessMetrics>& procs,
                           std::size_t max_ticks = 0) {
  if (history.empty()) return;

  std::map<std::uint32_t, std::optional<std::uint64_t>> deadlines;
  for (const auto& pm : procs) {
    deadlines[pm.pid.value] = pm.deadline;
  }

  std::cout << "\n\033[1;35m--- Execution Timeline (ASCII Gantt) ---\033[0m\n";
  std::size_t count = max_ticks > 0 ? std::min(history.size(), max_ticks) : history.size();

  if (count >= 100) {
    std::cout << "       ";
    for (std::size_t i = 0; i < count; ++i) {
      if (i % 100 == 0) {
        std::cout << ((i / 100) % 10);
      } else {
        std::cout << " ";
      }
    }
    std::cout << "\n";
  }

  std::cout << "Tick:  ";
  for (std::size_t i = 0; i < count; ++i) {
    if (i % 10 == 0) {
      std::cout << ((i / 10) % 10);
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
    if (history[i].is_context_switch) {
      std::cout << "\033[1;31mX\033[0m";
    } else if (history[i].running_pid.has_value()) {
      std::uint32_t p = history[i].running_pid->value;
      auto dl_it = deadlines.find(p);
      bool missed = (dl_it != deadlines.end() && dl_it->second.has_value() &&
                     history[i].tick.value >= *dl_it->second);
      const char* color = missed ? "\033[1;90m" : "\033[1;32m";
      std::cout << color << (p < 10 ? std::to_string(p) : "#") << "\033[0m";
    } else {
      std::cout << "\033[2m.\033[0m";
    }
  }
  std::cout << "\n       (Legend: \033[1;32mdigit\033[0m=Exec, \033[1;31mX\033[0m=Context Switch Overhead, "
               "\033[1;90mdigit\033[0m=Deadline Exceeded, .=Idle)\n";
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

std::string format_starts(const std::vector<std::uint64_t>& starts, bool full_list) {
  if (starts.empty()) return "-";
  std::ostringstream oss;
  const std::size_t limit = full_list ? starts.size() : std::min<std::size_t>(starts.size(), 4);
  for (std::size_t i = 0; i < limit; ++i) {
    if (i > 0) oss << ",";
    oss << starts[i];
  }
  if (!full_list && starts.size() > limit) {
    oss << "..(" << starts.size() << ")";
  }
  return oss.str();
}

void render_process_table(const std::vector<nvos::kernel::Kernel::ProcessMetrics>& procs, bool full_starts) {
  if (procs.empty()) return;

  std::size_t starts_w = 16;
  for (const auto& pm : procs) {
    starts_w = std::max<std::size_t>(starts_w, format_starts(pm.start_ticks, full_starts).size() + 2);
  }

  std::cout << "\n\033[1;34m[Per-Process Execution Summary]\033[0m\n"
            << std::left
            << std::setw(6)  << "PID"
            << std::setw(12) << "Name"
            << std::setw(9)  << "Arrival"
            << std::setw(7)  << "Exec"
            << std::setw(10) << "Deadline"
            << std::setw(7)  << "Prio"
            << std::setw(static_cast<int>(starts_w)) << "Starts"
            << std::setw(8)  << "Finish"
            << std::setw(7)  << "Wait"
            << std::setw(9)  << "Blocked"
            << std::setw(12) << "Turnaround"
            << "Deadline OK?\n";
  std::cout << std::string(99 + starts_w - 16, '-') << "\n";

  for (const auto& pm : procs) {
    std::string finish_str = pm.completion_tick.has_value() ? std::to_string(*pm.completion_tick) : "-";
    std::string deadline_str = pm.deadline.has_value() ? std::to_string(*pm.deadline) : "-";
    std::string ok_str = pm.deadline.has_value()
                             ? (pm.deadline_ok ? "\033[1;32mOK\033[0m" : "\033[1;31mMISS\033[0m")
                             : "N/A";

    std::cout << std::left
              << std::setw(6)  << pm.pid.value
              << std::setw(12) << pm.name
              << std::setw(9)  << pm.arrival
              << std::setw(7)  << pm.execution_time
              << std::setw(10) << deadline_str
              << std::setw(7)  << static_cast<unsigned>(pm.priority)
              << std::setw(static_cast<int>(starts_w)) << format_starts(pm.start_ticks, full_starts)
              << std::setw(8)  << finish_str
              << std::setw(7)  << pm.waiting_time
              << std::setw(9)  << pm.blocked_ticks
              << std::setw(12) << pm.turnaround_time
              << ok_str << "\n";
  }
  std::cout << "  Note: Turnaround = Finish - Arrival = Exec + Wait (Ready Queue) + Blocked (VM/IO).\n";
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
  std::optional<std::uint32_t> opt_overhead;
  std::optional<std::uint32_t> opt_disk_cost;
  std::optional<std::uint64_t> opt_seed;
  std::optional<std::uint32_t> opt_delay_ms;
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
    } else if (arg == "--overhead" && i + 1 < argc) {
      opt_overhead = static_cast<std::uint32_t>(std::stoul(argv[++i]));
    } else if (arg == "--disk-cost" && i + 1 < argc) {
      opt_disk_cost = static_cast<std::uint32_t>(std::stoul(argv[++i]));
    } else if (arg == "--seed" && i + 1 < argc) {
      opt_seed = static_cast<std::uint64_t>(std::stoull(argv[++i]));
    } else if (arg == "--delay" && i + 1 < argc) {
      opt_delay_ms = static_cast<std::uint32_t>(std::stoul(argv[++i]));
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

  // 1. Carrega cenário (TOML ou JSON), aplicando override de seed antes do sorteio de páginas
  auto scenario_res = nvos::scenario::ScenarioParser::from_file(scenario_file, opt_seed);
  if (!scenario_res.has_value()) {
    std::cerr << "\033[1;31mFailed to load scenario: " << scenario_res.error().message << "\033[0m\n";
    return 1;
  }
  auto cfg = *scenario_res;

  // Aplica overrides de linha de comando
  if (!opt_scheduler.empty()) cfg.scheduler = opt_scheduler;
  if (opt_quantum.has_value()) cfg.quantum = *opt_quantum;
  if (opt_overhead.has_value()) cfg.context_switch_overhead = *opt_overhead;
  if (opt_disk_cost.has_value()) cfg.disk_cost = *opt_disk_cost;
  if (opt_seed.has_value()) cfg.seed = *opt_seed;
  if (!opt_memory.empty()) cfg.memory_policy = opt_memory;
  if (opt_ticks.has_value()) cfg.max_ticks = nvos::core::Tick{*opt_ticks};

  if (!json_output) {
    print_banner();
    std::cout << "\033[1;32mScenario:\033[0m " << cfg.name << " (" << scenario_file << ")\n"
              << "\033[1;32mAlgorithms In Scope:\033[0m\n"
              << "  - CPU Scheduler:        " << cfg.scheduler
              << " (Quantum: " << cfg.quantum
              << ", Overhead: " << cfg.context_switch_overhead << ")\n"
              << "  - Page Replacement:     " << cfg.memory_policy
              << " (Frames: " << cfg.total_frames
              << ", TLB: " << cfg.tlb_capacity
              << ", Disk Cost: " << cfg.disk_cost
              << ", Seed: " << cfg.seed << ")\n"
              << "  - Physical Allocator:   First-Fit Contiguous Heap\n"
              << "  - Storage Engine:       Unix-Style Inode FileSystem + DMA Disk Controller\n"
              << "\033[1;32mProcesses:\033[0m " << cfg.processes.size() << "\n\n";
  }

  // 2. Instancia Escalonador
  auto sched = make_scheduler(cfg.scheduler, cfg.quantum, cfg.context_switch_overhead);

  // 3. Instancia Memória
  nvos::mem::SystemMemoryManager::Config mem_cfg;
  mem_cfg.tlb_capacity = cfg.tlb_capacity;
  mem_cfg.total_frames = cfg.total_frames;
  std::string mem_key = to_lower(cfg.memory_policy);
  if (mem_key == "fifo") {
    mem_cfg.replacement_policy = nvos::mem::ReplacementPolicyKind::Fifo;
  } else if (mem_key == "lru") {
    mem_cfg.replacement_policy = nvos::mem::ReplacementPolicyKind::Lru;
  } else {
    mem_cfg.replacement_policy = nvos::mem::ReplacementPolicyKind::Clock;
  }
  auto mem = std::make_unique<nvos::mem::SystemMemoryManager>(mem_cfg);

  // 4. Instancia Sistema de Ficheiros e Controlador de Disco
  auto fs = std::make_unique<nvos::fs::MockInodeFileSystem>();
  auto disk = std::make_unique<nvos::io::VirtualDiskController>();

  // 5. Cria Kernel com configurações do cenário
  nvos::kernel::KernelConfig kcfg;
  kcfg.context_switch_overhead = cfg.context_switch_overhead;
  kcfg.disk_cost = cfg.disk_cost;
  kcfg.seed = cfg.seed;

  nvos::kernel::Kernel kernel(std::move(sched), std::move(mem), std::move(fs), std::move(disk), kcfg);

  for (const auto& proc : cfg.processes) {
    kernel.spawn_process(proc.name, proc.arrival, proc.priority, proc.tape, proc.deadline, proc.num_pages);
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

    const bool step_mode = (verbose || opt_delay_ms.has_value()) && !json_output;
    if (step_mode) {
      const auto* snap = kernel.latest_snapshot();
      if (snap) {
        std::cout << "[Tick " << std::setw(4) << snap->tick.value << "] ";
        if (snap->is_context_switch) {
          std::cout << "\033[1;31mCTX SWITCH\033[0m | ";
        } else if (snap->running_pid.has_value()) {
          std::cout << "\033[1;32mRunning: PID " << snap->running_pid->value << "\033[0m | ";
        } else {
          std::cout << "\033[90mCPU IDLE\033[0m | ";
        }
        for (const auto& ev : snap->events) {
          std::cout << ev << "; ";
        }
        std::cout << std::endl;
      }
      if (opt_delay_ms.has_value() && *opt_delay_ms > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(*opt_delay_ms));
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
    root["cpu_idle_ticks"] = metrics.cpu_idle_ticks;
    root["cpu_utilization"] = metrics.cpu_utilization;
    root["cpu_idle_ratio"] = metrics.cpu_idle_ratio;
    root["processes_completed"] = metrics.processes_completed;
    root["throughput"] = metrics.throughput;
    root["avg_turnaround_time"] = metrics.avg_turnaround_time;
    root["avg_waiting_time"] = metrics.avg_waiting_time;
    root["context_switches"] = metrics.context_switches;
    root["preemptions"] = metrics.preemptions;
    root["deadlines_missed"] = metrics.deadlines_missed;

    nlohmann::json procs_arr = nlohmann::json::array();
    for (const auto& pm : metrics.process_metrics) {
      nlohmann::json pitem;
      pitem["pid"] = pm.pid.value;
      pitem["name"] = pm.name;
      pitem["arrival"] = pm.arrival;
      pitem["execution_time"] = pm.execution_time;
      pitem["priority"] = pm.priority;
      pitem["start_ticks"] = pm.start_ticks;
      if (pm.completion_tick.has_value()) {
        pitem["completion_tick"] = *pm.completion_tick;
      } else {
        pitem["completion_tick"] = nullptr;
      }
      if (pm.deadline.has_value()) {
        pitem["deadline"] = *pm.deadline;
      } else {
        pitem["deadline"] = nullptr;
      }
      pitem["waiting_time"] = pm.waiting_time;
      pitem["blocked_ticks"] = pm.blocked_ticks;
      pitem["turnaround_time"] = pm.turnaround_time;
      pitem["deadline_ok"] = pm.deadline_ok;
      procs_arr.push_back(pitem);
    }
    root["process_metrics"] = procs_arr;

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

    root["disk_telemetry"] = {
        {"disk_transfers", metrics.disk_transfers},
        {"sectors_read", metrics.sectors_read},
        {"sectors_written", metrics.sectors_written},
    };

    nlohmann::json timeline_arr = nlohmann::json::array();
    for (const auto& snap : kernel.history()) {
      nlohmann::json sitem;
      sitem["tick"] = snap.tick.value;
      if (snap.running_pid.has_value()) {
        sitem["running_pid"] = snap.running_pid->value;
      } else {
        sitem["running_pid"] = nullptr;
      }
      sitem["is_context_switch"] = snap.is_context_switch;

      auto pids_to_json = [](const std::vector<nvos::core::Pid>& pids) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& p : pids) arr.push_back(p.value);
        return arr;
      };
      sitem["ready_pids"] = pids_to_json(snap.ready_pids);
      sitem["blocked_pids"] = pids_to_json(snap.blocked_pids);
      sitem["sleeping_pids"] = pids_to_json(snap.sleeping_pids);
      sitem["terminated_pids"] = pids_to_json(snap.terminated_pids);
      sitem["deadline_missed_pids"] = pids_to_json(snap.deadline_missed_pids);
      sitem["events"] = snap.events;
      timeline_arr.push_back(std::move(sitem));
    }
    root["timeline"] = timeline_arr;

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
              << std::setw(30) << "  CPU Idle Ticks:" << metrics.cpu_idle_ticks << " ticks\n"
              << std::setw(30) << "  CPU Utilization:" << std::fixed << std::setprecision(2) << (metrics.cpu_utilization * 100.0) << "%\n"
              << std::setw(30) << "  CPU Idle Ratio:" << std::fixed << std::setprecision(2) << (metrics.cpu_idle_ratio * 100.0) << "%\n"
              << std::setw(30) << "  Completed Processes:" << metrics.processes_completed << " / " << cfg.processes.size() << "\n"
              << std::setw(30) << "  Throughput:" << std::fixed << std::setprecision(4) << metrics.throughput << " proc/tick\n"
              << std::setw(30) << "  Avg Turnaround Time:" << std::fixed << std::setprecision(2) << metrics.avg_turnaround_time << " ticks\n"
              << std::setw(30) << "  Avg Waiting Time:" << std::fixed << std::setprecision(2) << metrics.avg_waiting_time << " ticks\n"
              << std::setw(30) << "  Context Switches:" << metrics.context_switches << "\n"
              << std::setw(30) << "  Preemptions:" << metrics.preemptions << "\n"
              << std::setw(30) << "  Deadlines Missed:" << metrics.deadlines_missed << "\n\n";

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

    render_process_table(metrics.process_metrics, timeline || verbose);

    if (timeline || verbose) {
      render_ascii_timeline(kernel.history(), metrics.process_metrics);
    }

    if (show_memory_history || verbose) {
      render_memory_access_history(mem_history);
    }
  }

  return 0;
}
