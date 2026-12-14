# Análise Comparativa Quantitativa — Testes Públicos (`trabalho_final.pdf`)

Este documento publica os **Gráficos de Gantt esperados**, as **tabelas individuais por processo** e o **comparativo quantitativo consolidado** dos 3 cenários públicos exigidos na Página 4 de [`trabalho_final.pdf`](trabalho_final.pdf) (incluindo todos os **7 algoritmos obrigatórios** — `FCFS`, `SJF`, `Round-Robin`, `Priority`, `EDF`, `CFS-Sim`, `Autoral (ADAPT-OS)` — mais os **2 extras** `SRTF` e `MLFQ`, e a avaliação do **Módulo Bônus de Memória Virtual** com `Clock`, `LRU` e `FIFO`).

> **Convenção dos Gantts Textuais:**
> * `1`, `2`, `3`: execução útil na CPU de `P1`, `P2`, `P3` (em **verde** na UI/CLI; **cinza** nos ticks $t \ge \text{deadline}$).
> * `X`: sobrecarga de troca de contexto (`sobrecarga_contexto`, em **vermelho** na UI/CLI, contabilizada como CPU não-útil/ociosa).
> * `.`: CPU ociosa aguardando próxima chegada ou conclusão de *Page Fault* em disco.

---

## 1. Caso Base (Sem Memória Virtual)

**Arquivo:** [`data/scenarios/pdf_caso_base.json`](../data/scenarios/pdf_caso_base.json)
* **Parâmetros Globais:** `quantum = 2`, `sobrecarga_contexto = 1`
* **Carga de Processos:**
  * `P1`: `chegada = 0`, `execucao = 5`, `deadline = 8`, `prioridade = 2`
  * `P2`: `chegada = 1`, `execucao = 4`, `deadline = 12`, `prioridade = 1`
  * `P3`: `chegada = 3`, `execucao = 2`, `deadline = 20`, `prioridade = 3`

### 1.1. Resumo Quantitativo Comparativo (Todos os Escalonadores)

| Algoritmo | Tipo | Ticks Totais | CPU Útil | % CPU Ociosa | Throughput (proc/u.t.) | Turnaround Médio | Espera Média | Trocas Ctx | Preempções | Deadlines Estourados | Gantt (`t = 0 .. T-1`) |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| **FCFS / FIFO** | Obrigatório | **13** | 11 | **15,38%** | **0,2308** | 8,00 | 4,33 | **2** | **0** | **0** | `11111X2222X33` |
| **SJF** | Obrigatório | **13** | 11 | **15,38%** | **0,2308** | **7,33** | **3,67** | **2** | **0** | 1 (`P2`) | `11111X33X2222` |
| **Round-Robin (`q=2`)** | Obrigatório | 16 | 11 | 31,25% | 0,1875 | 12,33 | 8,67 | 5 | 3 | 2 (`P1, P2`) | `11X22X11X33X22X1` |
| **Priority (Preemptivo)** | Obrigatório | 14 | 11 | 21,43% | 0,2143 | 9,00 | 5,33 | 3 | 1 | 1 (`P1`) | `1X2222X1111X33` |
| **EDF** | Obrigatório | **13** | 11 | **15,38%** | **0,2308** | 8,00 | 4,33 | **2** | **0** | **0** | `11111X2222X33` |
| **CFS-Sim** | Obrigatório | 21 | 11 | 47,62% | 0,1429 | 17,67 | 14,00 | 10 | 8 | 2 (`P1, P2`) | `1X2X1X2X1X2X3X1X2X3X1` |
| **Autoral (`ADAPT-OS`)** | Obrigatório | **13** | 11 | **15,38%** | **0,2308** | 8,00 | 4,33 | **2** | **0** | **0** | `11111X2222X33` |
| *SRTF (Extra)* | Extra | **13** | 11 | **15,38%** | **0,2308** | **7,33** | **3,67** | **2** | **0** | 1 (`P2`) | `11111X33X2222` |
| *MLFQ (Extra)* | Extra | 15 | 11 | 26,67% | 0,2000 | 10,33 | 6,67 | 4 | 2 | 2 (`P1, P2`) | `11X22X33X111X22` |

### 1.2. Tabelas Finais por Processo (7 Algoritmos Obrigatórios)

#### A) `FCFS`, `EDF` e `Autoral (ADAPT-OS)` — Gantt: `11111X2222X33`
*(Os três convergem para o escalonamento ótimo em cumprimento de prazos neste cenário, porém por razões distintas: `FCFS` pela ordem de chegada; `EDF` porque $d_1=8 < d_2=12 < d_3=20$; `ADAPT-OS` porque em $t=1$ a menor folga de `P1` ($\text{slack}=3$) e a histerese adaptativa $H(1)=5,5$ impedem uma preempção precipitada por `P2` de prioridade 1, evitando o estouro de `P1` que ocorre no `Priority` puro).*

| ID | Chegada | Execução | Deadline | Prioridade | Início(s) | Término | Espera | Bloqueado | Turnaround | Deadline OK? |
| :-: | :-: | :-: | :-: | :-: | :---: | :-: | :-: | :-: | :-: | :-: |
| **P1** | 0 | 5 | 8 | 2 | `0` | 5 | 0 | 0 | 5 | **OK** |
| **P2** | 1 | 4 | 12 | 1 | `6` | 10 | 5 | 0 | 9 | **OK** |
| **P3** | 3 | 2 | 20 | 3 | `11` | 13 | 8 | 0 | 10 | **OK** |

#### B) `SJF` (Não Preemptivo) — Gantt: `11111X33X2222`
*(Minimiza espera média = 3,67 u.t. e turnaround médio = 7,33 u.t. ao priorizar `P3` (`exec=2`) em $t=5$, mas atrasa `P2` para término em $13 > 12$).*

| ID | Chegada | Execução | Deadline | Prioridade | Início(s) | Término | Espera | Bloqueado | Turnaround | Deadline OK? |
| :-: | :-: | :-: | :-: | :-: | :---: | :-: | :-: | :-: | :-: | :-: |
| **P1** | 0 | 5 | 8 | 2 | `0` | 5 | 0 | 0 | 5 | **OK** |
| **P2** | 1 | 4 | 12 | 1 | `9` | 13 | 8 | 0 | 12 | **ESTOURADO** |
| **P3** | 3 | 2 | 20 | 3 | `6` | 8 | 3 | 0 | 5 | **OK** |

#### C) `Round-Robin (quantum = 2)` — Gantt: `11X22X11X33X22X1`
*(Ilustra o custo de fatias curtas somadas a `sobrecarga_contexto = 1`: 5 trocas de contexto adicionam 5 u.t. não-úteis, elevando o término total para 16 u.t. e estourando `P1` nos ticks `[8..16]` e `P2` nos ticks `[12..14]`).*

| ID | Chegada | Execução | Deadline | Prioridade | Início(s) | Término | Espera | Bloqueado | Turnaround | Deadline OK? |
| :-: | :-: | :-: | :-: | :-: | :---: | :-: | :-: | :-: | :-: | :-: |
| **P1** | 0 | 5 | 8 | 2 | `0, 6, 15` | 16 | 11 | 0 | 16 | **ESTOURADO** |
| **P2** | 1 | 4 | 12 | 1 | `3, 12` | 14 | 9 | 0 | 13 | **ESTOURADO** |
| **P3** | 3 | 2 | 20 | 3 | `9` | 11 | 6 | 0 | 8 | **OK** |

#### D) `Priority` (Preemptivo, `1 = maior prioridade`) — Gantt: `1X2222X1111X33`
*(Em $t=1$, `P2` chega com `prioridade = 1` e preempta `P1` (`prioridade = 2`). `P2` conclui rapidamente em $t=6$, mas as duas trocas de contexto extras empurram o término de `P1` para $11 > 8$).*

| ID | Chegada | Execução | Deadline | Prioridade | Início(s) | Término | Espera | Bloqueado | Turnaround | Deadline OK? |
| :-: | :-: | :-: | :-: | :-: | :---: | :-: | :-: | :-: | :-: | :-: |
| **P1** | 0 | 5 | 8 | 2 | `0, 7` | 11 | 6 | 0 | 11 | **ESTOURADO** |
| **P2** | 1 | 4 | 12 | 1 | `2` | 6 | 1 | 0 | 5 | **OK** |
| **P3** | 3 | 2 | 20 | 3 | `12` | 14 | 9 | 0 | 11 | **OK** |

#### E) `CFS-Sim` ($vruntime_i += \Delta t \cdot 1.25^{(p_i - 1)}$) — Gantt: `1X2X1X2X1X2X3X1X2X3X1`
*(Pesos: $w(P_2)=1.25^0=1.0$, $w(P_1)=1.25^1=1.25$, $w(P_3)=1.25^2=1.5625$. Sem quantum fixo e com granularidade de 1 tick, o reequilíbrio contínuo de `vruntime` gera alternância máxima: 10 trocas de contexto equivalem a **47,62% de sobrecarga**, demonstrando por que o CFS real do Linux adota `sched_min_granularity_ns`).*

| ID | Chegada | Execução | Deadline | Prioridade | Início(s) | Término | Espera | Bloqueado | Turnaround | Deadline OK? |
| :-: | :-: | :-: | :-: | :-: | :---: | :-: | :-: | :-: | :-: | :-: |
| **P1** | 0 | 5 | 8 | 2 | `0, 4, 8, 14, 20` | 21 | 16 | 0 | 21 | **ESTOURADO** |
| **P2** | 1 | 4 | 12 | 1 | `2, 6, 10, 16` | 17 | 12 | 0 | 16 | **ESTOURADO** |
| **P3** | 3 | 2 | 20 | 3 | `12, 18` | 19 | 14 | 0 | 16 | **OK** |

---

## 2. Caso com Ociosidade (Validação de CPU Idle)

**Arquivo:** [`data/scenarios/pdf_caso_ociosidade.json`](../data/scenarios/pdf_caso_ociosidade.json)
* **Parâmetros:** `quantum = 2`, `sobrecarga_contexto = 1`
* **Processos:** `P1(chegada=0, exec=3, dl=6, prio=2)`, `P2(chegada=7, exec=4, dl=13, prio=1)`, `P3(chegada=15, exec=3, dl=20, prio=3)`

### Resultados (Idênticos nos 9 Escalonadores)
* **Gantt (`t = 0 .. 17`):** `111....2222....333`
* **Métricas Globais:** `Ticks Totais = 18` | `CPU Útil = 10` | `CPU Ociosa = 8 (44,44%)` | `Throughput = 0,1667 proc/u.t.` | `Turnaround Médio = 3,33 u.t.` | `Espera Média = 0,00 u.t.` | `Trocas de Contexto = 0` | `Preempções = 0` | `Deadlines Estourados = 0`.
* **Validação de Engenharia:**
  1. Nos intervalos `[3, 7)` e `[11, 15)`, não há processos prontos e a CPU permanece genuinamente ociosa (`.`) até a próxima chegada.
  2. Ao retomar execução após ociosidade (`t = 7` e `t = 15`), não há processo anterior ocupando a CPU, logo não se cobra `sobrecarga_contexto` indevida.
  3. Mesmo no `Round-Robin (q = 2)` e `MLFQ`, quando o quantum de `P1` expira em `t = 2` (ou `P2` em `t = 9`), a fila de prontos está vazia — o kernel renova a fatia sem registrar preempções falsas (`Preempções = 0`, `Início(s)` únicos `0`, `7`, `15`).

---

## 3. Caso com Memória Virtual (Módulo Bônus)

**Arquivo:** [`data/scenarios/pdf_caso_vm.json`](../data/scenarios/pdf_caso_vm.json)
* **Parâmetros:** `quantum = 2`, `sobrecarga_contexto = 1`, `custo_disco = 3`, `seed = 42`, `total_frames = 6`, `tlb_capacity = 4`
* **Processos e Páginas Virtuais Sorteadas (`std::mt19937_64(42)`):**
  * `P1` (`chegada=0, exec=5, dl=8, prio=2, num_paginas=6`): acessa VPNs `[0, 2, 4, 0, 5]` (4 páginas distintas).
  * `P2` (`chegada=1, exec=4, dl=12, prio=1, num_paginas=4`): acessa VPNs `[0, 0, 0, 2]` (2 páginas distintas, alta localidade temporal).
  * `P3` (`chegada=3, exec=6, dl=14, prio=3, num_paginas=3`): acessa VPNs `[1, 1, 0, 0, 1, 0]` (2 páginas distintas, alta localidade temporal).

### 3.1. Comparativo entre Escalonadores com Memória Virtual (`6 Frames`, `TLB = 4`, Política `Clock`)

| Algoritmo | Ticks Totais | CPU Útil | % CPU Ociosa | Turnaround Médio | Espera Média (Fila) | Page Faults | TLB Hits / Misses | Trocas Ctx | Preempções | Gantt (`t = 0 .. T-1`) |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| **FCFS** | 37 | 15 | 59,46% | 27,33 | 13,33 | 9 | 13 / 11 | **9** | 0 | `.X.X.X1.X222.X33.X1.X2X3333X1...1...1` |
| **SJF** | **34** | 15 | **55,88%** | **23,33** | **10,33** | **8** | 13 / 10 | **9** | 0 | `.X.X1.X222.X1.X2X11.X.X1X33...3333` |
| **Round-Robin** | 40 | 15 | 62,50% | 33,33 | 18,33 | 10 | 11 / 14 | 15 | 3 | `.X.X.X1.X22X33X1.X2.X.X1.X2X33X1.X.X1X33` |
| **Priority** | 36 | 15 | 58,33% | 24,33 | 11,33 | **8** | 14 / 9 | 11 | 2 | `.X.X1X222.X.X2X1.X.X11.X3X1X3...3333` |
| **EDF** | 37 | 15 | 59,46% | 27,00 | 14,00 | **8** | **15 / 8** | 12 | 3 | `.X.X1.X2X1.X2X11.X2X1X.X.X2X33...3333` |
| **CFS-Sim** | 41 | 15 | 63,41% | 34,33 | 21,33 | **8** | 14 / 9 | 18 | 8 | `.X.X1X2X.X2X1.X2X1X.X1X3X.X3X2X.X.X1X3333` |
| **Autoral (`ADAPT-OS`)** | **34** | 15 | **55,88%** | 27,33 | 14,33 | **8** | 12 / 11 | 11 | 1 | `.X.X1.X222X1.X.X11.X.X1X33.X2X3333` |
| *SRTF (Extra)* | 36 | 15 | 58,33% | 24,67 | 11,67 | **8** | 14 / 9 | 11 | 2 | `.X.X1.X222.X1X2X.X.X11.X3X1X3...3333` |
| *MLFQ (Extra)* | 40 | 15 | 62,50% | 30,33 | 16,33 | 9 | 14 / 10 | 12 | 3 | `.X.X.X1.X22X33X1X2.X.X.X2X3333X1...1...1` |

### 3.2. Exemplo de Decomposição de Tempo com VM (`Autoral ADAPT-OS` vs. `Round-Robin`)

Observe como `Turnaround = Execução + Espera (Fila) + Bloqueado (Disco)` captura com exatidão a penalidade de *Page Faults* (`custo_disco = 3` ticks por falta):

| Algoritmo | ID | Chegada | Execução | Bloqueado (VM) | Espera (Fila) | Término | Turnaround | Page Faults do Processo |
| :--- | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :--- |
| **Autoral (`ADAPT-OS`)** | `P1` | 0 | 5 | **12** (`4 × 3`) | 6 | 23 | **23** | 4 faltas compulsórias (VPNs `0, 2, 4, 5`) |
| **Autoral (`ADAPT-OS`)** | `P2` | 1 | 4 | **6** (`2 × 3`) | 18 | 29 | **28** | 2 faltas compulsórias (VPNs `0, 2`) |
| **Autoral (`ADAPT-OS`)** | `P3` | 3 | 6 | **6** (`2 × 3`) | 19 | 34 | **31** | 2 faltas compulsórias (VPNs `1, 0`) |
| **Round-Robin (`q=2`)** | `P1` | 0 | 5 | **15** (`5 × 3`) | 17 | 37 | **37** | 4 compulsórias + **1 falta de substituição** |
| **Round-Robin (`q=2`)** | `P2` | 1 | 4 | **6** (`2 × 3`) | 16 | 27 | **26** | 2 faltas compulsórias |
| **Round-Robin (`q=2`)** | `P3` | 3 | 6 | **9** (`3 × 3`) | 22 | 40 | **37** | 2 compulsórias + **1 falta de substituição** |

### 3.3. Comparativo entre Políticas de Substituição de Páginas (`Clock` vs. `LRU` vs. `FIFO`) sob Pressão de RAM (`4 Frames`, `TLB = 2`)

Reduzindo a memória física para `total_frames = 4` e `tlb_capacity = 2` no mesmo cenário (`seed = 42`), a soma dos *working sets* ($4 + 2 + 2 = 8$ páginas) é o dobro da RAM física disponível, expondo diferenças diretas entre `Clock`, `LRU` e `FIFO`:

| Escalonador | Política VM | Ticks Totais | Turnaround Médio | Espera Média | Page Faults | TLB Hits | Observação |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| **FCFS** | `LRU` | 38 | **28,67** | **13,67** | 10 | **6** | Menor *turnaround* no FCFS ao preservar páginas recentes de `P3`. |
| **FCFS** | `Clock` / `FIFO` | 38 | 29,33 | 14,33 | 10 | 5 | Segunda chance / ordem de carga expulsa página ativa 1 vez a mais antes do término de `P3`. |
| **CFS-Sim** | `LRU` | **43** | **36,33** | 22,33 | **9** | 11 | **Economiza 1 Page Fault (-3 u.t.)** frente a `Clock` e `FIFO` (46 ticks, 10 faltas) na intercalação fina. |
| **CFS-Sim** | `Clock` / `FIFO` | 46 | 37,33 | 22,33 | 10 | 14 | Maior rotatividade expulsa página quente de `P3` durante alternância de `vruntime`. |
| **Autoral (`ADAPT-OS`)** | `Clock` | **36** | 30,67 | 16,67 | **9** | 7 | Melhor tempo total (**36 u.t.**) combinando `ADAPT-OS` + `Clock` (segunda chance protege VPN 0). |
| **Autoral (`ADAPT-OS`)** | `LRU` | 39 | **30,33** | **15,33** | 10 | **9** | Menor *turnaround* médio (**30,33 u.t.**) no `ADAPT-OS`. |
| **Autoral (`ADAPT-OS`)** | `FIFO` | 39 | 31,67 | 16,67 | 10 | 9 | Pior desempenho (anomalia de substituição por ignorar frequência/recência de uso). |

---

## 4. Conclusões-Chave para o Relatório Final (4–6 Páginas)

1. **Trade-off Justiça vs. Sobrecarga de Contexto:** Com `sobrecarga_contexto = 1`, escalonadores de fatia ultra-curta (`CFS-Sim` com 47,6% de ociosidade e `Round-Robin q=2` com 31,3%) sofrem degradação severa de *throughput* e estouram deadlines que algoritmos não-preemptivos ou sensíveis a prazo (`EDF`, `ADAPT-OS`, 15,4% de ociosidade) cumprem com folga.
2. **Conflito entre Tempo Médio (`SJF`), Prioridade Estática (`Priority`) e Prazos (`EDF` / `ADAPT-OS`):** O `SJF` atinge o menor *turnaround* médio teórico (7,33 u.t.), mas sacrifica deadlines de processos intermediários (`P2`). O `Priority` protege o processo de prioridade 1 (`P2`), mas faz `P1` estourar o prazo. O `ADAPT-OS` equilibra os 4 fatores com histerese adaptativa $H(c_{\text{ctx}})$, igualando os `0` estouros do `EDF` sem desperdiçar trocas de contexto.
3. **Acoplamento entre Escalonamento de CPU e *Working Set* na Memória Virtual (Modelo de Denning):** No caso com VM (`6 quadros` para $4 + 2 + 2 = 8$ páginas únicas), o escalonamento `Round-Robin` mantém os 3 processos simultaneamente residentes, provocando *thrashing* parcial (**10 page faults**, 40 ticks). Já `SJF` e `Autoral (ADAPT-OS)` concentram a execução em subconjuntos cujo *working set* cabe nos 6 quadros físicos, sofrendo apenas as **8 faltas compulsórias** (*cold misses*) e reduzindo o tempo total para **34 ticks** (-15%).
