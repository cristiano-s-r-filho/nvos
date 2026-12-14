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
  "${SCRIPT_DIR}/build.sh" $( [[ "${CONFIG}" == "Debug" ]] && echo "--debug" || echo "--release" )
fi

echo "[test] Executando suíte CTest (${CONFIG})..."
ctest --test-dir build --build-config "${CONFIG}" --output-on-failure

if [[ "${RUN_WEB}" -eq 1 ]]; then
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
fi

echo "[test] Todos os testes passaram."
