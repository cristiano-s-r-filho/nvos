param(
  [int]$Port = 5173
)

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot
Push-Location $RepoRoot

try {
  & "$PSScriptRoot\test.ps1" -Web
  if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

  $BaseUrl = "http://localhost:$Port"
  $serverOnline = $false
  try {
    $null = Invoke-RestMethod -Uri "$BaseUrl/api/scenarios" -Method GET -TimeoutSec 2
    $serverOnline = $true
  } catch {
    $serverOnline = $false
  }

  if (-not $serverOnline) {
    Write-Host "[debug-web] Nenhum servidor ativo em $BaseUrl. Inicie com .\scripts\dev-web.ps1 para testar rotas /api/* ao vivo." -ForegroundColor Yellow
    exit 0
  }

  Write-Host "[debug-web] Testando rotas /api/* em $BaseUrl ..." -ForegroundColor Cyan
  $scenarios = Invoke-RestMethod -Uri "$BaseUrl/api/scenarios" -Method GET
  Write-Host "  GET /api/scenarios -> $($scenarios.scenarios.Count) cenarios"

  $payload = @{
    format = "json"
    scenario = @{
      name = "Smoke Test"
      algoritmo = "EDF"
      quantum = 2
      sobrecarga_contexto = 1
      custo_disco = 3
      seed = 42
      processos = @(
        @{ id = "P1"; chegada = 0; execucao = 5; prioridade = 2; deadline = 8; num_paginas = 0 },
        @{ id = "P2"; chegada = 1; execucao = 4; prioridade = 1; deadline = 12; num_paginas = 0 }
      )
    }
  } | ConvertTo-Json -Depth 5

  $sim = Invoke-RestMethod -Uri "$BaseUrl/api/simulate" -Method POST -Body $payload -ContentType "application/json"
  Write-Host "  POST /api/simulate -> ticks=$($sim.total_ticks), timeline=$($sim.timeline.Count), dlMiss=$($sim.deadlines_missed)"

  $cmp = Invoke-RestMethod -Uri "$BaseUrl/api/compare" -Method POST -Body $payload -ContentType "application/json"
  Write-Host "  POST /api/compare  -> $($cmp.comparisons.Count) algoritmos"

  Write-Host "[debug-web] Tudo OK." -ForegroundColor Green
} finally {
  Pop-Location
}
