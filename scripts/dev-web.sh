#!/usr/bin/env bash
set -euo pipefail

PORT="${1:-5173}"

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
cd "${REPO_ROOT}"

BIN="build/apps/cli/nvos"
if [[ ! -x "${BIN}" ]]; then
  echo "[dev-web] Binário C++ não encontrado. Compilando..."
  "${SCRIPT_DIR}/build.sh"
fi

if command -v npm >/dev/null 2>&1; then
  cd apps/web
  if [[ ! -d "node_modules" ]]; then
    echo "[dev-web] Instalando dependências npm em apps/web..."
    npm install
  fi
  echo "[dev-web] Iniciando servidor UI em http://localhost:${PORT} ..."
  npm run dev -- --port "${PORT}"
elif command -v podman >/dev/null 2>&1 && podman image exists docker.io/library/node:20-bookworm-slim 2>/dev/null; then
  echo "[dev-web] 'npm' ausente no host; iniciando servidor UI via Podman em http://localhost:${PORT} ..."
  exec podman run --rm -it --security-opt label=disable \
    -p "${PORT}:${PORT}" \
    -v "${REPO_ROOT}:/work:Z" -w /work/apps/web \
    docker.io/library/node:20-bookworm-slim \
    bash -lc "[ -d node_modules ] || npm ci --no-audit --no-fund; npm run dev -- --host 0.0.0.0 --port ${PORT}"
else
  echo "[dev-web] ERRO: 'npm' não encontrado no PATH." >&2
  echo "  Fedora: sudo dnf install -y nodejs npm" >&2
  exit 127
fi
