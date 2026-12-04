param(
  [int]$Port = 5173,
  [ValidateSet("Debug", "Release")]
  [string]$Config = "Debug"
)

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot
Push-Location $RepoRoot

try {
  $Exe = "build\apps\cli\$Config\nvos.exe"
  if (-not (Test-Path $Exe)) {
    Write-Host "[dev-web] Binario C++ nao encontrado. Compilando..." -ForegroundColor Yellow
    & "$PSScriptRoot\build.ps1" -Config $Config
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
  }

  Push-Location "apps\web"
  try {
    if (-not (Test-Path "node_modules")) {
      Write-Host "[dev-web] Instalando dependencias npm em apps/web..." -ForegroundColor Yellow
      npm install
      if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }

    Write-Host "[dev-web] Iniciando servidor UI em http://localhost:$Port ..." -ForegroundColor Green
    npm run dev -- --port $Port
  } finally {
    Pop-Location
  }
} finally {
  Pop-Location
}
