# Scripts (`nvos`)

Scripts PowerShell simples para compilar, testar, executar a CLI e subir/debugar a UI Web.
Todos podem ser executados a partir da raiz do repositório:

| Script | Público | Descrição |
| :--- | :--- | :--- |
| `.\scripts\build.ps1` | Dev | Configura o CMake (VS 2022 x64) e compila o simulador C++ (`nvos.exe`) e testes. |
| `.\scripts\test.ps1` | Dev | Roda a suíte CTest (`-Web` também roda `svelte-check` e `vite build`). |
| `.\scripts\run-cli.ps1` | Usuário / Dev | Executa um cenário na CLI (`-Scenario`, `-Scheduler`, `-Overhead`, `-Timeline`, `-Json`, etc.). |
| `.\scripts\compare.ps1` | Usuário / Dev | Compara todos os 9 escalonadores em um cenário exibindo métricas e Gantt. |
| `.\scripts\dev-web.ps1` | Usuário / Dev | Garante o binário C++ e `node_modules` e sobe a UI Web em `http://localhost:5173`. |
| `.\scripts\debug-web.ps1` | Dev | Executa checagem de tipos (`svelte-check`), build e smoke-test dos endpoints `/api/*`. |

## Exemplos rápidos

```powershell
# Compilar e testar tudo
.\scripts\build.ps1
.\scripts\test.ps1 -Web

# Subir a UI Web (compila/instala se necessário)
.\scripts\dev-web.ps1

# Rodar Caso Base do PDF na CLI com Gantt
.\scripts\run-cli.ps1 -Scenario data\scenarios\pdf_caso_base.json -Scheduler Priority -Timeline

# Comparar todos os algoritmos no Caso Base
.\scripts\compare.ps1 -Scenario data\scenarios\pdf_caso_base.json
```
