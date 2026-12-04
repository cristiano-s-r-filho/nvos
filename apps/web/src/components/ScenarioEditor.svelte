<script lang="ts">
  import { createEventDispatcher } from 'svelte';
  import type {
    MemoryPolicyName,
    PresetScenario,
    ProcessInput,
    ScenarioInput,
    SchedulerName,
  } from '../types';

  export let scenario: ScenarioInput;
  export let presets: PresetScenario[] = [];
  export let rawMode = false;
  export let rawFormat: 'json' | 'toml' = 'json';
  export let rawText = '';
  export let loading = false;

  const dispatch = createEventDispatcher<{
    run: void;
    compare: void;
    loadPreset: PresetScenario;
  }>();

  const schedulers: { value: SchedulerName; label: string }[] = [
    { value: 'FCFS', label: 'FCFS / FIFO (Não Preemptivo)' },
    { value: 'SJF', label: 'SJF (Não Preemptivo)' },
    { value: 'SRTF', label: 'SRTF (SJF Preemptivo)' },
    { value: 'RoundRobin', label: 'Round-Robin (Quantum Fixo)' },
    { value: 'Priority', label: 'Prioridades (Preemptivo)' },
    { value: 'EDF', label: 'EDF — Earliest Deadline First' },
    { value: 'CFS-Sim', label: 'CFS-Sim (vruntime Linux)' },
    { value: 'Autoral', label: 'Autoral (ADAPT-OS)' },
    { value: 'MLFQ', label: 'MLFQ (Multi-Level Feedback Queue)' },
  ];

  const memoryPolicies: MemoryPolicyName[] = ['Clock', 'LRU', 'FIFO'];

  let selectedPresetFile = '';
  let fileInput: HTMLInputElement;

  function addProcess() {
    const nextIdx = scenario.processos.length + 1;
    const newProc: ProcessInput = {
      id: `P${nextIdx}`,
      chegada: 0,
      execucao: 4,
      prioridade: 1,
      deadline: 15,
      num_paginas: 0,
    };
    scenario.processos = [...scenario.processos, newProc];
  }

  function removeProcess(index: number) {
    scenario.processos = scenario.processos.filter((_, i) => i !== index);
  }

  function updateDeadline(index: number, e: Event) {
    const input = e.currentTarget as HTMLInputElement;
    const v = input.value;
    scenario.processos[index].deadline = v === '' ? null : Number(v);
  }

  function toggleRawMode() {
    if (!rawMode) {
      rawFormat = 'json';
      rawText = JSON.stringify(scenario, null, 2);
      rawMode = true;
    } else {
      if (rawFormat === 'json') {
        try {
          const parsed = JSON.parse(rawText);
          applyParsedJson(parsed);
        } catch {
          // Mantém cenário atual se JSON tiver erro até usuário corrigir
        }
      }
      rawMode = false;
    }
  }

  function applyParsedJson(parsed: Record<string, any>) {
    scenario = {
      name: parsed.name ?? 'Cenário Importado',
      algoritmo: parsed.algoritmo ?? parsed.scheduler ?? scenario.algoritmo,
      quantum: Number(parsed.quantum ?? scenario.quantum),
      sobrecarga_contexto: Number(
        parsed.sobrecarga_contexto ?? parsed.context_switch_overhead ?? scenario.sobrecarga_contexto
      ),
      custo_disco: Number(parsed.custo_disco ?? parsed.disk_cost ?? scenario.custo_disco),
      seed: Number(parsed.seed ?? scenario.seed),
      memory_policy: parsed.memory_policy ?? scenario.memory_policy,
      total_frames: Number(parsed.total_frames ?? scenario.total_frames),
      tlb_capacity: Number(parsed.tlb_capacity ?? scenario.tlb_capacity),
      max_ticks: Number(parsed.max_ticks ?? scenario.max_ticks),
      processos: Array.isArray(parsed.processos)
        ? parsed.processos.map((p: any, idx: number) => ({
            id: String(p.id ?? p.nome ?? p.name ?? `P${idx + 1}`),
            chegada: Number(p.chegada ?? p.arrival ?? 0),
            execucao: Number(p.execucao ?? p.execution ?? 4),
            prioridade: Number(p.prioridade ?? p.priority ?? 1),
            deadline:
              p.deadline !== undefined && p.deadline !== null
                ? Number(p.deadline)
                : p.prazo !== undefined && p.prazo !== null
                  ? Number(p.prazo)
                  : null,
            num_paginas: Number(p.num_paginas ?? p.num_pages ?? 0),
            sequencia: Array.isArray(p.sequencia) ? p.sequencia : undefined,
          }))
        : scenario.processos,
    };
  }

  function handlePresetChange() {
    const found = presets.find((p) => p.file === selectedPresetFile);
    if (found) {
      dispatch('loadPreset', found);
    }
  }

  async function handleFileUpload(e: Event) {
    const target = e.target as HTMLInputElement;
    const file = target.files?.[0];
    if (!file) return;
    const text = await file.text();
    const isToml = file.name.toLowerCase().endsWith('.toml');
    if (isToml) {
      rawFormat = 'toml';
      rawText = text;
      rawMode = true;
    } else {
      try {
        const parsed = JSON.parse(text);
        applyParsedJson(parsed);
        rawFormat = 'json';
        rawText = JSON.stringify(parsed, null, 2);
        rawMode = false;
      } catch {
        rawFormat = 'json';
        rawText = text;
        rawMode = true;
      }
    }
    target.value = '';
  }

  function exportJson() {
    const content = rawMode ? rawText : JSON.stringify(scenario, null, 2);
    const blob = new Blob([content], { type: 'application/json' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `cenario_nvos.${rawMode && rawFormat === 'toml' ? 'toml' : 'json'}`;
    a.click();
    URL.revokeObjectURL(url);
  }
</script>

<section class="card">
  <div class="card-header">
    <div>
      <h2 class="card-title">Configuração do Cenário &amp; Processos</h2>
      <p class="subtitle">
        Configure os parâmetros globais, edite os processos ou carregue um caso público do PDF.
      </p>
    </div>

    <div class="toolbar">
      <select
        class="preset-select"
        bind:value={selectedPresetFile}
        on:change={handlePresetChange}
        aria-label="Carregar cenário pronto"
      >
        <option value="">Carregar cenário pronto...</option>
        {#each presets as preset}
          <option value={preset.file}>{preset.label} ({preset.file})</option>
        {/each}
      </select>

      <input
        bind:this={fileInput}
        type="file"
        accept=".json,.toml"
        style="display: none"
        on:change={handleFileUpload}
      />
      <button class="btn btn-sm" type="button" on:click={() => fileInput.click()}>
        Importar JSON/TOML
      </button>
      <button class="btn btn-sm" type="button" on:click={exportJson}> Exportar </button>
      <button class="btn btn-sm" type="button" on:click={toggleRawMode}>
        {rawMode ? 'Modo Formulário' : 'Editor JSON/TOML'}
      </button>
    </div>
  </div>

  <!-- Parâmetros Globais -->
  <div class="params-grid">
    <div class="field span-2">
      <label for="cfg-alg">Algoritmo de Escalonamento</label>
      <select id="cfg-alg" bind:value={scenario.algoritmo}>
        {#each schedulers as s}
          <option value={s.value}>{s.label}</option>
        {/each}
      </select>
    </div>

    <div class="field">
      <label for="cfg-quantum">Quantum (u.t.)</label>
      <input id="cfg-quantum" type="number" min="1" bind:value={scenario.quantum} />
    </div>

    <div class="field">
      <label for="cfg-overhead">Sobrecarga Contexto</label>
      <input
        id="cfg-overhead"
        type="number"
        min="0"
        bind:value={scenario.sobrecarga_contexto}
      />
    </div>

    <div class="field">
      <label for="cfg-disk">Custo Disco (Page Fault)</label>
      <input id="cfg-disk" type="number" min="1" bind:value={scenario.custo_disco} />
    </div>

    <div class="field">
      <label for="cfg-seed">Seed (Determinismo)</label>
      <input id="cfg-seed" type="number" min="0" bind:value={scenario.seed} />
    </div>

    <div class="field">
      <label for="cfg-mem">Política Memória</label>
      <select id="cfg-mem" bind:value={scenario.memory_policy}>
        {#each memoryPolicies as mp}
          <option value={mp}>{mp}</option>
        {/each}
      </select>
    </div>

    <div class="field">
      <label for="cfg-frames">Frames Físicos</label>
      <input id="cfg-frames" type="number" min="1" bind:value={scenario.total_frames} />
    </div>
  </div>

  {#if rawMode}
    <div class="raw-editor">
      <div class="raw-bar">
        <span class="badge badge-neutral">Modo Raw ({rawFormat.toUpperCase()})</span>
        <span class="hint">
          Os overrides acima (Algoritmo, Quantum, Sobrecarga, Custo Disco, Memória) continuam sendo aplicados na execução.
        </span>
      </div>
      <textarea bind:value={rawText} rows="12" class="mono raw-textarea" spellcheck="false" />
    </div>
  {:else}
    <div class="procs-section">
      <div class="procs-header">
        <span class="procs-title">Processos ({scenario.processos.length})</span>
        <button class="btn btn-sm" type="button" on:click={addProcess}>+ Adicionar Processo</button>
      </div>

      <div class="table-wrap">
        <table class="data-table">
          <thead>
            <tr>
              <th>ID / Nome</th>
              <th>Chegada</th>
              <th>Execução (CPU)</th>
              <th>Prioridade (1=maior)</th>
              <th>Deadline (opcional)</th>
              <th>Núm. Páginas (VM)</th>
              <th>Ações</th>
            </tr>
          </thead>
          <tbody>
            {#each scenario.processos as proc, i}
              <tr>
                <td>
                  <input class="cell-input" type="text" bind:value={proc.id} />
                </td>
                <td>
                  <input class="cell-input num" type="number" min="0" bind:value={proc.chegada} />
                </td>
                <td>
                  <input class="cell-input num" type="number" min="1" bind:value={proc.execucao} />
                </td>
                <td>
                  <input class="cell-input num" type="number" min="0" bind:value={proc.prioridade} />
                </td>
                <td>
                  <input
                    class="cell-input num"
                    type="number"
                    min="0"
                    placeholder="-"
                    value={proc.deadline ?? ''}
                    on:input={(e) => updateDeadline(i, e)}
                  />
                </td>
                <td>
                  <input class="cell-input num" type="number" min="0" bind:value={proc.num_paginas} />
                </td>
                <td>
                  <button
                    class="btn btn-sm btn-danger"
                    type="button"
                    disabled={scenario.processos.length <= 1}
                    on:click={() => removeProcess(i)}
                  >
                    Remover
                  </button>
                </td>
              </tr>
            {/each}
          </tbody>
        </table>
      </div>
    </div>
  {/if}

  <div class="actions-footer">
    <button class="btn" type="button" disabled={loading} on:click={() => dispatch('compare')}>
      Comparar Todos os Algoritmos
    </button>
    <button class="btn btn-primary" type="button" disabled={loading} on:click={() => dispatch('run')}>
      {loading ? 'Simulando...' : 'Executar Simulação'}
    </button>
  </div>
</section>

<style>
  .subtitle {
    margin: 0.15rem 0 0;
    font-size: 0.84rem;
    color: var(--text-muted);
  }

  .toolbar {
    display: flex;
    flex-wrap: wrap;
    gap: 0.45rem;
    align-items: center;
  }

  .preset-select {
    padding: 0.35rem 0.55rem;
    border-radius: 7px;
    border: 1px solid var(--border);
    background: var(--surface);
    font-size: 0.83rem;
    max-width: 260px;
  }

  .params-grid {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(150px, 1fr));
    gap: 0.75rem;
    margin-bottom: 1rem;
  }

  .span-2 {
    grid-column: span 2;
  }

  @media (max-width: 640px) {
    .span-2 {
      grid-column: span 1;
    }
  }

  .procs-section {
    border-top: 1px solid var(--border);
    padding-top: 0.85rem;
  }

  .procs-header {
    display: flex;
    justify-content: space-between;
    align-items: center;
    margin-bottom: 0.55rem;
  }

  .procs-title {
    font-size: 0.88rem;
    font-weight: 650;
  }

  .table-wrap {
    overflow-x: auto;
  }

  .cell-input {
    width: 100%;
    min-width: 72px;
    padding: 0.3rem 0.45rem;
    border: 1px solid var(--border);
    border-radius: 5px;
    background: var(--surface);
  }

  .cell-input.num {
    max-width: 90px;
  }

  .raw-editor {
    border-top: 1px solid var(--border);
    padding-top: 0.85rem;
  }

  .raw-bar {
    display: flex;
    align-items: center;
    gap: 0.65rem;
    margin-bottom: 0.5rem;
    flex-wrap: wrap;
  }

  .hint {
    font-size: 0.8rem;
    color: var(--text-muted);
  }

  .raw-textarea {
    width: 100%;
    padding: 0.65rem;
    border: 1px solid var(--border);
    border-radius: 7px;
    resize: vertical;
    font-size: 0.84rem;
    background: #f8fafc;
  }

  .actions-footer {
    display: flex;
    justify-content: flex-end;
    gap: 0.65rem;
    margin-top: 1rem;
    padding-top: 0.85rem;
    border-top: 1px solid var(--border);
    flex-wrap: wrap;
  }
</style>
