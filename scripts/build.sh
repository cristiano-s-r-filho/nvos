#!/usr/bin/env bash
set -euo pipefail

CONFIG="Release"
CLEAN=0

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
    --clean|-c)
      CLEAN=1
      shift
      ;;
    *)
      echo "Uso: $0 [--debug|--release] [--clean]" >&2
      exit 1
      ;;
  esac
done

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
cd "${REPO_ROOT}"

if [[ "${CLEAN}" -eq 1 && -d "build" ]]; then
  echo "[build] Removendo diretório build/..."
  rm -rf build
fi

echo "[build] Configurando CMake (${CONFIG})..."
cmake -B build -DCMAKE_BUILD_TYPE="${CONFIG}" -DNVOS_BUILD_TESTS=ON

echo "[build] Compilando nvos (${CONFIG})..."
cmake --build build --config "${CONFIG}" --parallel

echo "[build] Concluído com sucesso (binário em build/apps/cli/nvos)."
