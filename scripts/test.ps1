param(
  [ValidateSet("Debug", "Release")]
  [string]$Config = "Debug",
  [switch]$Web
)

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot
Push-Location $RepoRoot

try {
  if (-not (Test-Path "build\CTestTestfile.cmake")) {
    & "$PSScriptRoot\build.ps1" -Config $Config
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
  }

  Write-Host "[test] Executando suite CTest ($Config)..." -ForegroundColor Cyan
  ctest --test-dir build --build-config $Config --output-on-failure
  if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

  if ($Web) {
    Push-Location "apps\web"
    try {
      if (-not (Test-Path "node_modules")) {
        Write-Host "[test] Instalando dependencias npm..." -ForegroundColor Yellow
        npm install
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
      }
      Write-Host "[test] Executando svelte-check..." -ForegroundColor Cyan
      npm run check
      if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

      Write-Host "[test] Executando vite build..." -ForegroundColor Cyan
      npm run build
      if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    } finally {
      Pop-Location
    }
  }

  Write-Host "[test] Todos os testes passaram." -ForegroundColor Green
} finally {
  Pop-Location
}
