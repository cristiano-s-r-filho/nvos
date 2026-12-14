# Documentação Técnica — Simulador `nvos`

Este diretório reúne a especificação oficial do trabalho final, a documentação arquitetural consolidada da implementação atual (**C++23 + Svelte/Vite**), a análise comparativa quantitativa dos testes públicos e o histórico de concepção arquitetural do projeto.

---

## Documentos Principais (Implementação Atual)

* **[`trabalho_final.pdf`](trabalho_final.pdf)** — Especificação oficial da disciplina de Sistemas Operacionais (algoritmos obrigatórios, regras do `CFS-Sim`, entradas/saídas, testes públicos e rubrica).
* **[`arquitetura_atual_cpp23_svelte.md`](arquitetura_atual_cpp23_svelte.md)** — **Referência canônica da implementação entregue**: motor de eventos discretos em C++23, ciclo *Two-Phase Commit*, os 9 escalonadores, MMU com TLB e paginação em 2 níveis, CLI e interface Web em Svelte + TypeScript + Vite.
* **[`analise_comparativa_pdf.md`](analise_comparativa_pdf.md)** — **Resultados oficiais dos 3 Testes Públicos do PDF** (`Caso Base`, `Caso com Ociosidade` e `Caso com Memória Virtual`): Gantts esperados, métricas individuais/globais de todos os algoritmos (inclusive `CFS-Sim` e `Autoral ADAPT-OS`) e comparação `Clock` vs. `LRU` vs. `FIFO`.

---

## Histórico de Design Inicial (ADR / Fase Conceitual)

> [!NOTE]
> Os documentos abaixo em `concepts_brief.md` e `designs/` registram a fase inicial de concepção e revisão multi-lente da arquitetura (originalmente prototipada em Rust/Cargo/Dioxus antes da decisão de engenharia do commit `9e12b8f` que migrou o núcleo para **C++23/CMake/Catch2** e o frontend para **Svelte 4 + Vite**). Os princípios fundamentais — determinismo por `Tick(u64)`, PCB inspirado em Tanenbaum em Arena geracional, ciclo *Two-Phase Commit* e isolamento de subsistemas — foram preservados integralmente no port C++23.

* [`concepts_brief.md`](concepts_brief.md) — Brief conceitual original.
* [`designs/nvos_simulator.md`](designs/nvos_simulator.md) e [`designs/SITEMAP.md`](designs/SITEMAP.md) — Estudo de design inicial e especificações conceituais dos subsistemas (`designs/subsystems/`) e relatórios de revisão (`designs/review/`).
