# Scripts (`nvos`)

Scripts utilitários multiplataforma — **Bash (`.sh`) para Linux/macOS** e **PowerShell (`.ps1`) para Windows** — para compilar, testar, executar a CLI, comparar escalonadores e subir a UI Web.

Todos podem ser executados a partir da raiz do repositório:

| Linux / macOS (`.sh`) | Windows (`.ps1`) | Descrição |
| :--- | :--- | :--- |
| `./scripts/build.sh` | `.\scripts\build.ps1` | Configura o CMake e compila o simulador C++23 (`nvos`) e a suíte de testes. |
| `./scripts/test.sh` | `.\scripts\test.ps1` | Executa a suíte CTest (`--web` / `-Web` também roda `svelte-check` e `vite build`). |
| `./scripts/compare.sh` | `.\scripts\compare.ps1` | Compara todos os 9 escalonadores em um cenário exibindo métricas e Gantt. |
| `./scripts/dev-web.sh` | `.\scripts\dev-web.ps1` | Garante o binário C++ e `node_modules` e sobe a UI Web em `http://localhost:5173`. |
| — | `.\scripts\run-cli.ps1` | Wrapper PowerShell para executar um cenário na CLI com flags nomeadas. |
| — | `.\scripts\debug-web.ps1` | Checagem de tipos (`svelte-check`), build e smoke-test dos endpoints `/api/*`. |

## Exemplos rápidos (Linux / macOS)

```bash
# Compilar e rodar todos os testes (C++ e Web)
./scripts/build.sh
./scripts/test.sh --web

# Subir a UI Web (compila/instala se necessário)
./scripts/dev-web.sh

# Rodar Caso Base do PDF na CLI com Gantt colorido
./build/apps/cli/nvos run data/scenarios/pdf_caso_base.json --scheduler Priority --timeline

# Comparar todos os algoritmos no Caso Base
./scripts/compare.sh data/scenarios/pdf_caso_base.json
```

## Exemplos rápidos (Windows PowerShell)

```powershell
# Compilar e testar tudo
.\scripts\build.ps1
.\scripts\test.ps1 -Web

# Subir a UI Web (compila/instala se necessário)
.\scripts\dev-web.ps1

# Comparar todos os algoritmos no Caso Base
.\scripts\compare.ps1 -Scenario data\scenarios\pdf_caso_base.json
```
