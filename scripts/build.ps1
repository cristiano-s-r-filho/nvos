param(
  [ValidateSet("Debug", "Release")]
  [string]$Config = "Debug",
  [switch]$Clean
)

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot
Push-Location $RepoRoot

try {
  if ($Clean -and (Test-Path "build")) {
    Write-Host "[build] Removendo diretorio build/..." -ForegroundColor Yellow
    Remove-Item -Recurse -Force "build"
  }

  if (-not (Test-Path "build\CMakeCache.txt")) {
    Write-Host "[build] Configurando CMake (Visual Studio 17 2022 x64)..." -ForegroundColor Cyan
    cmake -B build -G "Visual Studio 17 2022" -A x64
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
  }

  Write-Host "[build] Compilando nvos ($Config)..." -ForegroundColor Cyan
  cmake --build build --config $Config --parallel
  if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

  Write-Host "[build] Concluido com sucesso." -ForegroundColor Green
} finally {
  Pop-Location
}
