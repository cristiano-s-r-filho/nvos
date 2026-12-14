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

if ! command -v cmake >/dev/null 2>&1; then
  if command -v podman >/dev/null 2>&1 && podman image exists nvos-cpp-dev:local 2>/dev/null; then
    echo "[build] 'cmake' ausente no host; executando build via Podman (nvos-cpp-dev:local)..."
    FLAGS=("$( [[ "${CONFIG}" == "Debug" ]] && echo "--debug" || echo "--release" )")
    [[ "${CLEAN}" -eq 1 ]] && FLAGS+=("--clean")
    exec podman run --rm --security-opt label=disable \
      -v "${REPO_ROOT}:/work:Z" -w /work \
      nvos-cpp-dev:local bash scripts/build.sh "${FLAGS[@]}"
  fi
  echo "[build] ERRO: 'cmake' não encontrado no PATH." >&2
  echo "  Fedora: sudo dnf install -y cmake gcc-c++ ninja-build git" >&2
  echo "  Ubuntu: sudo apt-get install -y cmake g++ ninja-build git" >&2
  exit 127
fi

if [[ "${CLEAN}" -eq 1 && -d "build" ]]; then
  echo "[build] Removendo diretório build/..."
  rm -rf build
fi

echo "[build] Configurando CMake (${CONFIG})..."
cmake -B build -DCMAKE_BUILD_TYPE="${CONFIG}" -DNVOS_BUILD_TESTS=ON

echo "[build] Compilando nvos (${CONFIG})..."
cmake --build build --config "${CONFIG}" --parallel

echo "[build] Concluído com sucesso (binário em build/apps/cli/nvos)."
