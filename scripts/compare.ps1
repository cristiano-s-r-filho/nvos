param(
  [string]$Scenario = "data\scenarios\pdf_caso_base.json",
  [ValidateSet("Debug", "Release")]
  [string]$Config = "Debug",
  [string[]]$Algorithms = @("FCFS", "SJF", "SRTF", "RoundRobin", "Priority", "EDF", "CFS-Sim", "Autoral", "MLFQ")
)

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot
Push-Location $RepoRoot

try {
  $Exe = "build\apps\cli\$Config\nvos.exe"
  if (-not (Test-Path $Exe)) {
    & "$PSScriptRoot\build.ps1" -Config $Config
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
  }

  Write-Host "=== Comparativo: $Scenario ===" -ForegroundColor Cyan
  foreach ($alg in $Algorithms) {
    $out = & $Exe run $Scenario --scheduler $alg --timeline | Out-String
    $ganttLine = (($out -split "`n" | Where-Object { $_ -match "^CPU:" }) -join "").Trim()
    $j = (& $Exe run $Scenario --scheduler $alg --json | Out-String) | ConvertFrom-Json

    Write-Host ("{0,-12} | ticks={1,3} busy={2,3} idle={3,3} ({4,5:N1}%) | avgTA={5,6:N2} avgW={6,6:N2} | ctx={7,2} pre={8,2} dlMiss={9} pf={10,2} | {11}" -f `
      $alg, $j.total_ticks, $j.cpu_busy_ticks, $j.cpu_idle_ticks, ($j.cpu_idle_ratio * 100), `
      $j.avg_turnaround_time, $j.avg_waiting_time, $j.context_switches, $j.preemptions, $j.deadlines_missed, `
      $j.memory_telemetry.page_faults, $ganttLine)
  }
} finally {
  Pop-Location
}
