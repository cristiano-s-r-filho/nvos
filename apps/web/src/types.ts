export type SchedulerName =
  | 'FCFS'
  | 'SJF'
  | 'SRTF'
  | 'RoundRobin'
  | 'Priority'
  | 'EDF'
  | 'CFS-Sim'
  | 'Autoral'
  | 'MLFQ';

export type MemoryPolicyName = 'Clock' | 'LRU' | 'FIFO';

export interface ProcessInput {
  id: string;
  chegada: number;
  execucao: number;
  prioridade: number;
  deadline: number | null;
  num_paginas: number;
  sequencia?: string[];
}

export interface ScenarioInput {
  name: string;
  algoritmo: SchedulerName;
  quantum: number;
  sobrecarga_contexto: number;
  custo_disco: number;
  seed: number;
  memory_policy: MemoryPolicyName;
  total_frames: number;
  tlb_capacity: number;
  max_ticks: number;
  processos: ProcessInput[];
}

export interface ProcessMetric {
  pid: number;
  name: string;
  arrival: number;
  execution_time: number;
  priority: number;
  start_ticks: number[];
  completion_tick: number | null;
  deadline: number | null;
  waiting_time: number;
  blocked_ticks: number;
  turnaround_time: number;
  deadline_ok: boolean;
}

export interface MemoryAccessRecord {
  tick: number;
  pid: number;
  virtual_address: number;
  vpn: number;
  tlb_hit: boolean;
  page_hit: boolean;
  frame: number;
  details: string;
}

export interface TickSnapshot {
  tick: number;
  running_pid: number | null;
  is_context_switch: boolean;
  ready_pids: number[];
  blocked_pids: number[];
  sleeping_pids: number[];
  terminated_pids: number[];
  deadline_missed_pids: number[];
  events: string[];
}

export interface SimulationResult {
  scenario: string;
  algorithms: {
    cpu_scheduler: string;
    page_replacement_policy: string;
    heap_allocator: string;
    storage_engine: string;
  };
  total_ticks: number;
  wall_time_ms: number;
  cpu_busy_ticks: number;
  cpu_idle_ticks: number;
  cpu_utilization: number;
  cpu_idle_ratio: number;
  processes_completed: number;
  throughput: number;
  avg_turnaround_time: number;
  avg_waiting_time: number;
  context_switches: number;
  preemptions: number;
  deadlines_missed: number;
  process_metrics: ProcessMetric[];
  memory_telemetry: {
    page_accesses: number;
    page_hits: number;
    page_hit_ratio: number;
    page_faults: number;
    tlb_hits: number;
    tlb_misses: number;
    tlb_hit_ratio: number;
    access_history: MemoryAccessRecord[];
  };
  disk_telemetry: {
    disk_transfers: number;
    sectors_read: number;
    sectors_written: number;
  };
  timeline: TickSnapshot[];
}

export interface PresetScenario {
  file: string;
  label: string;
  format: 'json' | 'toml';
  content: string;
}

export interface ComparisonEntry {
  algorithm: string;
  result: SimulationResult;
}
