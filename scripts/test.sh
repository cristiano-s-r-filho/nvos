#!/usr/bin/env bash
set -euo pipefail

CONFIG="Release"
RUN_WEB=0

while [[ $# -gt 0 ]]; do
  case "$1" in
    --debug|-d)
      CONFIG="Debug"
      shift
      ;;
    --release|-r)
      CONFIG="Release"
      shift
      ;;
    --web|-w)
      RUN_WEB=1
      shift
      ;;
    *)
      echo "Uso: $0 [--debug|--release] [--web]" >&2
      exit 1
      ;;
  esac
done

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
cd "${REPO_ROOT}"

if [[ ! -f "build/CTestTestfile.cmake" ]]; then
  "${SCRIPT_DIR}/build.sh" "$( [[ "${CONFIG}" == "Debug" ]] && echo "--debug" || echo "--release" )"
fi

if command -v ctest >/dev/null 2>&1; then
  echo "[test] Executando suíte CTest (${CONFIG})..."
  ctest --test-dir build --build-config "${CONFIG}" --output-on-failure
elif command -v podman >/dev/null 2>&1 && podman image exists nvos-cpp-dev:local 2>/dev/null; then
  echo "[test] 'ctest' ausente no host; executando suíte CTest via Podman (nvos-cpp-dev:local)..."
  podman run --rm --security-opt label=disable \
    -v "${REPO_ROOT}:/work:Z" -w /work \
    nvos-cpp-dev:local ctest --test-dir build --build-config "${CONFIG}" --output-on-failure
else
  echo "[test] ERRO: 'ctest' não encontrado no PATH." >&2
  echo "  Fedora: sudo dnf install -y cmake gcc-c++ ninja-build" >&2
  echo "  Ubuntu: sudo apt-get install -y cmake g++ ninja-build" >&2
  exit 127
fi

if [[ "${RUN_WEB}" -eq 1 ]]; then
  if command -v npm >/dev/null 2>&1; then
    pushd apps/web >/dev/null
    if [[ ! -d "node_modules" ]]; then
      echo "[test] Instalando dependências npm..."
      npm install
    fi
    echo "[test] Executando svelte-check..."
    npm run check
    echo "[test] Executando vite build..."
    npm run build
    popd >/dev/null
  elif command -v podman >/dev/null 2>&1 && podman image exists docker.io/library/node:20-bookworm-slim 2>/dev/null; then
    echo "[test] 'npm' ausente no host; validando Web UI via Podman (node:20-bookworm-slim)..."
    podman run --rm --security-opt label=disable \
      -v "${REPO_ROOT}:/work:Z" -w /work/apps/web \
      docker.io/library/node:20-bookworm-slim \
      bash -lc '[ -d node_modules ] || npm ci --no-audit --no-fund; npm run check && npm run build'
  else
    echo "[test] ERRO: 'npm' não encontrado no PATH." >&2
    echo "  Fedora: sudo dnf install -y nodejs npm" >&2
    exit 127
  fi
fi

echo "[test] Todos os testes passaram."
