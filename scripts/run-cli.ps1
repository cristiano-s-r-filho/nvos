param(
  [string]$Scenario = "data\scenarios\pdf_caso_base.json",
  [string]$Scheduler = "",
  [int]$Quantum = -1,
  [int]$Overhead = -1,
  [int]$DiskCost = -1,
  [string]$Memory = "",
  [int]$Ticks = -1,
  [ValidateSet("Debug", "Release")]
  [string]$Config = "Debug",
  [switch]$Timeline,
  [switch]$MemoryHistory,
  [switch]$VerboseLog,
  [switch]$Json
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

  $ArgsList = @("run", $Scenario)
  if ($Scheduler -ne "") { $ArgsList += @("--scheduler", $Scheduler) }
  if ($Quantum -ge 0) { $ArgsList += @("--quantum", "$Quantum") }
  if ($Overhead -ge 0) { $ArgsList += @("--overhead", "$Overhead") }
  if ($DiskCost -ge 0) { $ArgsList += @("--disk-cost", "$DiskCost") }
  if ($Memory -ne "") { $ArgsList += @("--memory", $Memory) }
  if ($Ticks -gt 0) { $ArgsList += @("--ticks", "$Ticks") }
  if ($Timeline) { $ArgsList += "--timeline" }
  if ($MemoryHistory) { $ArgsList += "--memory-history" }
  if ($VerboseLog) { $ArgsList += "--verbose" }
  if ($Json) { $ArgsList += "--json" }

  & $Exe @ArgsList
  exit $LASTEXITCODE
} finally {
  Pop-Location
}
