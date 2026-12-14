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

cd apps/web
if [[ ! -d "node_modules" ]]; then
  echo "[dev-web] Instalando dependências npm em apps/web..."
  npm install
fi

echo "[dev-web] Iniciando servidor UI em http://localhost:${PORT} ..."
npm run dev -- --port "${PORT}"
