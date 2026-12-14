#!/usr/bin/env bash
set -euo pipefail

SCENARIO="${1:-data/scenarios/pdf_caso_base.json}"
ALGORITHMS=("FCFS" "SJF" "SRTF" "RoundRobin" "Priority" "EDF" "CFS-Sim" "Autoral" "MLFQ")

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
cd "${REPO_ROOT}"

BIN="build/apps/cli/nvos"
if [[ ! -x "${BIN}" ]]; then
  "${SCRIPT_DIR}/build.sh"
fi

echo "=== Comparativo: ${SCENARIO} ==="
for alg in "${ALGORITHMS[@]}"; do
  gantt_line="$("${BIN}" run "${SCENARIO}" --scheduler "${alg}" --timeline | grep -E '^CPU:' | sed 's/\x1b\[[0-9;]*m//g' || true)"
  json_out="$("${BIN}" run "${SCENARIO}" --scheduler "${alg}" --json)"
  python3 -c '
import json, sys
alg, gantt, raw = sys.argv[1], sys.argv[2], sys.argv[3]
j = json.loads(raw)
print(
    f"{alg:<12} | ticks={j[\"total_ticks\"]:3d} busy={j[\"cpu_busy_ticks\"]:3d} "
    f"idle={j[\"cpu_idle_ticks\"]:3d} ({j[\"cpu_idle_ratio\"]*100:5.1f}%) | "
    f"avgTA={j[\"avg_turnaround_time\"]:6.2f} avgW={j[\"avg_waiting_time\"]:6.2f} | "
    f"ctx={j[\"context_switches\"]:2d} pre={j[\"preemptions\"]:2d} "
    f"dlMiss={j[\"deadlines_missed\"]} pf={j[\"memory_telemetry\"][\"page_faults\"]:2d} | {gantt}"
)
' "${alg}" "${gantt_line}" "${json_out}"
done
