<script lang="ts">
  import { createEventDispatcher } from 'svelte';
  import type { ComparisonEntry, SimulationResult } from '../types';

  export let comparisons: ComparisonEntry[] = [];
  export let loading = false;

  const dispatch = createEventDispatcher<{
    selectResult: SimulationResult;
    rerunCompare: void;
  }>();

  $: bestTurnaround =
    comparisons.length > 0
      ? Math.min(...comparisons.map((c) => c.result.avg_turnaround_time))
      : 0;
  $: bestWait =
    comparisons.length > 0 ? Math.min(...comparisons.map((c) => c.result.avg_waiting_time)) : 0;
  $: maxTurnaround =
    comparisons.length > 0
      ? Math.max(...comparisons.map((c) => c.result.avg_turnaround_time), 1)
      : 1;

  function fmt(n: number, d = 2): string {
    return Number.isFinite(n) ? n.toFixed(d) : '0.00';
  }
</script>

<section class="card">
  <div class="card-header">
    <div>
      <h2 class="card-title">Comparativo Quantitativo entre Algoritmos</h2>
      <p class="subtitle">
        Executa o mesmo cenário em todos os escalonadores para comparar Turnaround, Espera, Deadlines e Trocas de Contexto.
      </p>
    </div>

    <button
      class="btn btn-primary btn-sm"
      type="button"
      disabled={loading}
      on:click={() => dispatch('rerunCompare')}
    >
      {loading ? 'Comparando...' : 'Atualizar Comparativo'}
    </button>
  </div>

  {#if comparisons.length === 0}
    <div class="empty-state">
      Clique em <strong>"Comparar Todos os Algoritmos"</strong> no editor ou em
      <strong>"Atualizar Comparativo"</strong> acima para gerar a tabela comparativa.
    </div>
  {:else}
    <div class="table-wrap">
      <table class="data-table">
        <thead>
          <tr>
            <th>Algoritmo</th>
            <th>Ticks Totais</th>
            <th>% Ociosa</th>
            <th>Turnaround Médio</th>
            <th>Espera Média</th>
            <th>Throughput</th>
            <th>Trocas Ctx</th>
            <th>Preempções</th>
            <th>DL Estourados</th>
            <th>Page Faults</th>
            <th>Ação</th>
          </tr>
        </thead>
        <tbody>
          {#each comparisons as item}
            {@const r = item.result}
            <tr>
              <td><strong>{r.algorithms.cpu_scheduler}</strong></td>
              <td class="mono">{r.total_ticks}</td>
              <td class="mono">{fmt(r.cpu_idle_ratio * 100, 1)}%</td>
              <td class="mono">
                <span class:best={Math.abs(r.avg_turnaround_time - bestTurnaround) < 1e-6}>
                  {fmt(r.avg_turnaround_time)}
                </span>
                <div class="bar-track">
                  <div
                    class="bar-fill"
                    style="width: {(r.avg_turnaround_time / maxTurnaround) * 100}%"
                  ></div>
                </div>
              </td>
              <td class="mono">
                <span class:best={Math.abs(r.avg_waiting_time - bestWait) < 1e-6}>
                  {fmt(r.avg_waiting_time)}
                </span>
              </td>
              <td class="mono">{fmt(r.throughput, 4)}</td>
              <td class="mono">{r.context_switches}</td>
              <td class="mono">{r.preemptions}</td>
              <td>
                <span class="badge {r.deadlines_missed === 0 ? 'badge-ok' : 'badge-miss'}">
                  {r.deadlines_missed}
                </span>
              </td>
              <td class="mono">{r.memory_telemetry.page_faults}</td>
              <td>
                <button
                  class="btn btn-sm"
                  type="button"
                  on:click={() => dispatch('selectResult', r)}
                >
                  Ver Gantt
                </button>
              </td>
            </tr>
          {/each}
        </tbody>
      </table>
    </div>
  {/if}
</section>

<style>
  .subtitle {
    margin: 0.15rem 0 0;
    font-size: 0.84rem;
    color: var(--text-muted);
  }

  .empty-state {
    padding: 2rem 1rem;
    text-align: center;
    color: var(--text-muted);
    background: var(--surface-alt);
    border-radius: 8px;
  }

  .table-wrap {
    overflow-x: auto;
  }

  .best {
    color: #166534;
    font-weight: 700;
  }

  .bar-track {
    margin-top: 0.25rem;
    height: 5px;
    width: 90px;
    background: var(--surface-alt);
    border-radius: 999px;
    overflow: hidden;
  }

  .bar-fill {
    height: 100%;
    background: var(--primary);
    border-radius: 999px;
  }
</style>
