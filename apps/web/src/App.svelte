<script lang="ts">
  import { onMount } from 'svelte';
  import CompareView from './components/CompareView.svelte';
  import GanttChart from './components/GanttChart.svelte';
  import MetricsPanel from './components/MetricsPanel.svelte';
  import ScenarioEditor from './components/ScenarioEditor.svelte';
  import type {
    ComparisonEntry,
    PresetScenario,
    ScenarioInput,
    SimulationResult,
  } from './types';

  type Tab = 'simulator' | 'compare' | 'guide';

  let activeTab: Tab = 'simulator';
  let presets: PresetScenario[] = [];
  let rawMode = false;
  let rawFormat: 'json' | 'toml' = 'json';
  let rawText = '';

  let scenario: ScenarioInput = {
    name: 'PDF - Caso Base (sem memoria virtual)',
    algoritmo: 'RoundRobin',
    quantum: 2,
    sobrecarga_contexto: 1,
    custo_disco: 3,
    seed: 42,
    memory_policy: 'Clock',
    total_frames: 64,
    tlb_capacity: 8,
    max_ticks: 1000,
    processos: [
      { id: 'P1', chegada: 0, execucao: 5, prioridade: 2, deadline: 8, num_paginas: 0 },
      { id: 'P2', chegada: 1, execucao: 4, prioridade: 1, deadline: 12, num_paginas: 0 },
      { id: 'P3', chegada: 3, execucao: 2, prioridade: 3, deadline: 20, num_paginas: 0 },
    ],
  };

  let simResult: SimulationResult | null = null;
  let comparisons: ComparisonEntry[] = [];
  let loading = false;
  let errorMsg = '';

  function buildPayload() {
    const overrides = {
      scheduler: scenario.algoritmo,
      quantum: scenario.quantum,
      overhead: scenario.sobrecarga_contexto,
      diskCost: scenario.custo_disco,
      seed: scenario.seed,
      memory: scenario.memory_policy,
      maxTicks: scenario.max_ticks,
    };

    if (rawMode) {
      return {
        format: rawFormat,
        raw: rawText,
        overrides,
      };
    }

    return {
      format: 'json',
      scenario,
      overrides,
    };
  }

  async function runSimulation() {
    loading = true;
    errorMsg = '';
    try {
      const res = await fetch('/api/simulate', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(buildPayload()),
      });
      const data = await res.json();
      if (!res.ok) {
        throw new Error(data.error ?? 'Falha ao executar simulação');
      }
      simResult = data as SimulationResult;
      activeTab = 'simulator';
    } catch (err) {
      errorMsg = err instanceof Error ? err.message : String(err);
    } finally {
      loading = false;
    }
  }

  async function runComparison() {
    loading = true;
    errorMsg = '';
    try {
      const res = await fetch('/api/compare', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(buildPayload()),
      });
      const data = await res.json();
      if (!res.ok) {
        throw new Error(data.error ?? 'Falha ao comparar algoritmos');
      }
      comparisons = data.comparisons ?? [];
      activeTab = 'compare';
    } catch (err) {
      errorMsg = err instanceof Error ? err.message : String(err);
    } finally {
      loading = false;
    }
  }

  function handleLoadPreset(e: CustomEvent<PresetScenario>) {
    const preset = e.detail;
    if (preset.format === 'toml') {
      rawFormat = 'toml';
      rawText = preset.content;
      rawMode = true;
      const mSched = preset.content.match(/^scheduler\s*=\s*"([^"]+)"/m);
      const mQ = preset.content.match(/^quantum\s*=\s*(\d+)/m);
      const mMem = preset.content.match(/^memory_policy\s*=\s*"([^"]+)"/m);
      if (mSched) scenario.algoritmo = mSched[1] as ScenarioInput['algoritmo'];
      if (mQ) scenario.quantum = Number(mQ[1]);
      if (mMem) scenario.memory_policy = mMem[1] as ScenarioInput['memory_policy'];
    } else {
      try {
        const parsed = JSON.parse(preset.content);
        rawFormat = 'json';
        rawText = preset.content;
        rawMode = false;
        scenario = {
          name: parsed.name ?? preset.label,
          algoritmo: parsed.algoritmo ?? parsed.scheduler ?? 'RoundRobin',
          quantum: Number(parsed.quantum ?? 2),
          sobrecarga_contexto: Number(parsed.sobrecarga_contexto ?? 1),
          custo_disco: Number(parsed.custo_disco ?? 3),
          seed: Number(parsed.seed ?? 42),
          memory_policy: parsed.memory_policy ?? 'Clock',
          total_frames: Number(parsed.total_frames ?? 64),
          tlb_capacity: Number(parsed.tlb_capacity ?? 8),
          max_ticks: Number(parsed.max_ticks ?? 1000),
          processos: (parsed.processos ?? []).map((p: any, idx: number) => ({
            id: String(p.id ?? p.nome ?? `P${idx + 1}`),
            chegada: Number(p.chegada ?? 0),
            execucao: Number(p.execucao ?? 4),
            prioridade: Number(p.prioridade ?? 1),
            deadline: p.deadline ?? p.prazo ?? null,
            num_paginas: Number(p.num_paginas ?? 0),
            sequencia: p.sequencia,
          })),
        };
      } catch {
        rawFormat = 'json';
        rawText = preset.content;
        rawMode = true;
      }
    }
    runSimulation();
  }

  onMount(async () => {
    try {
      const res = await fetch('/api/scenarios');
      if (res.ok) {
        const data = await res.json();
        presets = data.scenarios ?? [];
      }
    } catch {
      // ignore
    }
    await runSimulation();
  });
</script>

<div class="app-shell">
  <header class="topbar">
    <div class="brand">
      <span class="logo-dot"></span>
      <div>
        <h1>nvos</h1>
        <span class="tagline">Simulador Determinístico de Escalonamento &amp; SO (C++23)</span>
      </div>
    </div>

    <nav class="tabs" aria-label="Navegação principal">
      <button
        class="tab-btn"
        class:active={activeTab === 'simulator'}
        type="button"
        on:click={() => (activeTab = 'simulator')}
      >
        Simulador &amp; Gantt
      </button>
      <button
        class="tab-btn"
        class:active={activeTab === 'compare'}
        type="button"
        on:click={() => (activeTab = 'compare')}
      >
        Comparativo
      </button>
      <button
        class="tab-btn"
        class:active={activeTab === 'guide'}
        type="button"
        on:click={() => (activeTab = 'guide')}
      >
        Referência
      </button>
    </nav>
  </header>

  <main class="container">
    {#if errorMsg}
      <div class="error-banner" role="alert">
        <strong>Erro:</strong> {errorMsg}
      </div>
    {/if}

    <ScenarioEditor
      bind:scenario
      bind:rawMode
      bind:rawFormat
      bind:rawText
      {presets}
      {loading}
      on:run={runSimulation}
      on:compare={runComparison}
      on:loadPreset={handleLoadPreset}
    />

    {#if activeTab === 'simulator'}
      {#if simResult}
        <GanttChart result={simResult} />
        <MetricsPanel result={simResult} />
      {/if}
    {:else if activeTab === 'compare'}
      <CompareView
        {comparisons}
        {loading}
        on:rerunCompare={runComparison}
        on:selectResult={(e) => {
          simResult = e.detail;
          activeTab = 'simulator';
        }}
      />
    {:else}
      <section class="card guide-card">
        <h2 class="card-title">Guia Rápido dos Algoritmos &amp; Métricas</h2>
        <div class="guide-grid">
          <div>
            <h3>Escalonadores Suportados</h3>
            <ul>
              <li><strong>FCFS / FIFO:</strong> não preemptivo, atende por ordem de chegada.</li>
              <li><strong>SJF / SRTF:</strong> menor tempo de execução (não preemptivo / preemptivo).</li>
              <li><strong>Round-Robin:</strong> preempção por quantum fixo configurado.</li>
              <li><strong>Prioridades:</strong> preemptivo (menor número = maior prioridade).</li>
              <li><strong>EDF:</strong> preemptivo, escolhe o menor deadline absoluto.</li>
              <li>
                <strong>CFS-Sim:</strong> justiça temporal com <code>vruntime += dt * 1.25^(p - 1)</code>.
              </li>
              <li>
                <strong>Autoral (ADAPT-OS):</strong> heurística combinando folga de deadline, burst restante, prioridade e aging com histerese.
              </li>
              <li><strong>MLFQ:</strong> múltiplas filas com realimentação e boost periódico.</li>
            </ul>
          </div>

          <div>
            <h3>Regras &amp; Memória Virtual</h3>
            <ul>
              <li><strong>Sobrecarga de contexto:</strong> cada troca entre processos adiciona <code>sobrecarga_contexto</code> ticks ociosos (em vermelho no Gantt).</li>
              <li><strong>Deadline:</strong> marcado com linha vertical tracejada; término maior que deadline marca o processo como estourado.</li>
              <li><strong>Memória Virtual (Bônus):</strong> defina <code>Núm. Páginas &gt; 0</code> e <code>Frames Físicos</code> reduzidos para observar Page Faults, TLB e políticas Clock / LRU / FIFO.</li>
            </ul>
          </div>
        </div>
      </section>
    {/if}
  </main>
</div>

<style>
  .app-shell {
    min-height: 100vh;
    display: flex;
    flex-direction: column;
  }

  .topbar {
    background: var(--surface);
    border-bottom: 1px solid var(--border);
    padding: 0.75rem 1.5rem;
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 1rem;
    flex-wrap: wrap;
    position: sticky;
    top: 0;
    z-index: 20;
  }

  .brand {
    display: flex;
    align-items: center;
    gap: 0.65rem;
  }

  .logo-dot {
    width: 12px;
    height: 12px;
    border-radius: 4px;
    background: var(--primary);
    box-shadow: 0 0 0 4px rgba(37, 99, 235, 0.14);
  }

  .brand h1 {
    margin: 0;
    font-size: 1.15rem;
    line-height: 1.1;
    font-family: var(--mono);
  }

  .tagline {
    font-size: 0.78rem;
    color: var(--text-muted);
  }

  .tabs {
    display: flex;
    gap: 0.35rem;
    background: var(--surface-alt);
    padding: 0.25rem;
    border-radius: 8px;
  }

  .tab-btn {
    border: none;
    background: transparent;
    padding: 0.4rem 0.85rem;
    border-radius: 6px;
    font-weight: 550;
    color: var(--text-muted);
    cursor: pointer;
  }

  .tab-btn.active {
    background: var(--surface);
    color: var(--text);
    box-shadow: 0 1px 2px rgba(15, 23, 42, 0.06);
  }

  .container {
    width: 100%;
    max-width: 1220px;
    margin: 1.25rem auto 2.5rem;
    padding: 0 1rem;
    display: flex;
    flex-direction: column;
    gap: 1rem;
  }

  .error-banner {
    background: var(--red-soft);
    border: 1px solid #fecaca;
    color: #991b1b;
    padding: 0.7rem 1rem;
    border-radius: 8px;
    font-size: 0.9rem;
  }

  .guide-grid {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(280px, 1fr));
    gap: 1.25rem;
    margin-top: 0.6rem;
    font-size: 0.9rem;
  }

  .guide-grid h3 {
    margin: 0 0 0.45rem;
    font-size: 0.95rem;
  }

  .guide-grid ul {
    margin: 0;
    padding-left: 1.2rem;
    display: flex;
    flex-direction: column;
    gap: 0.35rem;
  }
</style>
