<script lang="ts">
  import type { SimulationResult } from '../types';

  export let result: SimulationResult;

  function fmt(n: number, digits = 2): string {
    return Number.isFinite(n) ? n.toFixed(digits) : '0.00';
  }

  function exportResultJson() {
    const blob = new Blob([JSON.stringify(result, null, 2)], { type: 'application/json' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `resultado_${result.algorithms.cpu_scheduler.replace(/\s+/g, '_')}.json`;
    a.click();
    URL.revokeObjectURL(url);
  }
</script>

<div class="metrics-stack">
  <!-- Resumo Quantitativo -->
  <section class="card">
    <div class="card-header">
      <h2 class="card-title">Resumo Quantitativo</h2>
      <button class="btn btn-sm" type="button" on:click={exportResultJson}>
        Exportar Relatório JSON
      </button>
    </div>

    <div class="kpi-grid">
      <div class="kpi">
        <span class="kpi-label">Turnaround Médio</span>
        <span class="kpi-val">{fmt(result.avg_turnaround_time)} u.t.</span>
      </div>
      <div class="kpi">
        <span class="kpi-label">Espera Média</span>
        <span class="kpi-val">{fmt(result.avg_waiting_time)} u.t.</span>
      </div>
      <div class="kpi">
        <span class="kpi-label">Throughput</span>
        <span class="kpi-val">{fmt(result.throughput, 4)} proc/u.t.</span>
      </div>
      <div class="kpi">
        <span class="kpi-label">% CPU Ociosa</span>
        <span class="kpi-val">{fmt(result.cpu_idle_ratio * 100, 1)}%</span>
        <span class="kpi-sub">{result.cpu_idle_ticks} / {result.total_ticks} ticks</span>
      </div>
      <div class="kpi">
        <span class="kpi-label">Trocas de Contexto</span>
        <span class="kpi-val">{result.context_switches}</span>
      </div>
      <div class="kpi">
        <span class="kpi-label">Preempções</span>
        <span class="kpi-val">{result.preemptions}</span>
      </div>
      <div class="kpi">
        <span class="kpi-label">Deadlines Estourados</span>
        <span class="kpi-val" class:danger={result.deadlines_missed > 0}>
          {result.deadlines_missed}
        </span>
      </div>
      <div class="kpi">
        <span class="kpi-label">Tempo Total</span>
        <span class="kpi-val">{result.total_ticks} u.t.</span>
        <span class="kpi-sub">CPU útil: {result.cpu_busy_ticks} u.t.</span>
      </div>
    </div>
  </section>

  <!-- Tabela Final por Processo (conforme PDF) -->
  <section class="card">
    <div class="card-header">
      <h2 class="card-title">Tabela Final de Processos</h2>
    </div>

    <div class="table-wrap">
      <table class="data-table">
        <thead>
          <tr>
            <th>PID</th>
            <th>ID / Nome</th>
            <th>Chegada</th>
            <th>Execução</th>
            <th>Deadline</th>
            <th>Prioridade</th>
            <th>Início(s)</th>
            <th>Término</th>
            <th>Espera</th>
            <th>Bloqueado</th>
            <th>Turnaround</th>
            <th>Deadline OK?</th>
          </tr>
        </thead>
        <tbody>
          {#each result.process_metrics as pm}
            <tr>
              <td class="mono">{pm.pid}</td>
              <td><strong>{pm.name}</strong></td>
              <td class="mono">{pm.arrival}</td>
              <td class="mono">{pm.execution_time}</td>
              <td class="mono">{pm.deadline ?? '-'}</td>
              <td class="mono">{pm.priority}</td>
              <td class="mono">{pm.start_ticks.length ? pm.start_ticks.join(', ') : '-'}</td>
              <td class="mono">{pm.completion_tick ?? '-'}</td>
              <td class="mono">{pm.waiting_time}</td>
              <td class="mono">{pm.blocked_ticks ?? 0}</td>
              <td class="mono">{pm.turnaround_time}</td>
              <td>
                {#if pm.deadline === null}
                  <span class="badge badge-neutral">N/A</span>
                {:else if pm.deadline_ok}
                  <span class="badge badge-ok">OK</span>
                {:else}
                  <span class="badge badge-miss">ESTOURADO</span>
                {/if}
              </td>
            </tr>
          {/each}
        </tbody>
      </table>
    </div>
    <p class="formula-note">
      <strong>Decomposição de tempo:</strong>
      <code>Turnaround = Término − Chegada = Execução + Espera (fila de prontos) + Bloqueado (Page Fault / E/S)</code>.
      Quando <code>Bloqueado = 0</code>, vale exatamente <code>Espera = Turnaround − Execução</code> conforme a especificação do PDF.
    </p>
  </section>

  <!-- Módulo Bônus: Memória Virtual, TLB & Disco -->
  {#if result.memory_telemetry.page_accesses > 0 || result.disk_telemetry.disk_transfers > 0}
    <section class="card">
      <div class="card-header">
        <h2 class="card-title">
          Telemetria de Memória Virtual &amp; Disco
          <span class="badge badge-neutral">{result.algorithms.page_replacement_policy}</span>
        </h2>
      </div>

      <div class="kpi-grid small">
        <div class="kpi">
          <span class="kpi-label">Acessos à Página</span>
          <span class="kpi-val">{result.memory_telemetry.page_accesses}</span>
        </div>
        <div class="kpi">
          <span class="kpi-label">Page Hits</span>
          <span class="kpi-val">{result.memory_telemetry.page_hits}</span>
          <span class="kpi-sub">{fmt(result.memory_telemetry.page_hit_ratio * 100, 1)}%</span>
        </div>
        <div class="kpi">
          <span class="kpi-label">Page Faults</span>
          <span class="kpi-val" class:danger={result.memory_telemetry.page_faults > 0}>
            {result.memory_telemetry.page_faults}
          </span>
        </div>
        <div class="kpi">
          <span class="kpi-label">TLB Hits / Misses</span>
          <span class="kpi-val">
            {result.memory_telemetry.tlb_hits} / {result.memory_telemetry.tlb_misses}
          </span>
          <span class="kpi-sub">{fmt(result.memory_telemetry.tlb_hit_ratio * 100, 1)}% hit</span>
        </div>
        <div class="kpi">
          <span class="kpi-label">Transferências DMA</span>
          <span class="kpi-val">{result.disk_telemetry.disk_transfers}</span>
        </div>
      </div>

      {#if result.memory_telemetry.access_history.length > 0}
        <div class="table-wrap mem-history">
          <table class="data-table">
            <thead>
              <tr>
                <th>Tick</th>
                <th>PID</th>
                <th>End. Virtual</th>
                <th>VPN</th>
                <th>TLB</th>
                <th>Página</th>
                <th>Frame</th>
                <th>Detalhes</th>
              </tr>
            </thead>
            <tbody>
              {#each result.memory_telemetry.access_history as rec}
                <tr>
                  <td class="mono">{rec.tick}</td>
                  <td class="mono">{rec.pid}</td>
                  <td class="mono">0x{rec.virtual_address.toString(16).toUpperCase().padStart(8, '0')}</td>
                  <td class="mono">{rec.vpn}</td>
                  <td>
                    <span class="badge {rec.tlb_hit ? 'badge-ok' : 'badge-miss'}">
                      {rec.tlb_hit ? 'HIT' : 'MISS'}
                    </span>
                  </td>
                  <td>
                    <span class="badge {rec.page_hit ? 'badge-ok' : 'badge-miss'}">
                      {rec.page_hit ? 'HIT' : 'FAULT'}
                    </span>
                  </td>
                  <td class="mono">{rec.page_hit ? rec.frame : '-'}</td>
                  <td>{rec.details}</td>
                </tr>
              {/each}
            </tbody>
          </table>
        </div>
      {/if}
    </section>
  {/if}
</div>

<style>
  .metrics-stack {
    display: flex;
    flex-direction: column;
    gap: 1rem;
  }

  .kpi-grid {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(150px, 1fr));
    gap: 0.65rem;
  }

  .kpi {
    padding: 0.7rem 0.85rem;
    background: var(--surface-alt);
    border-radius: 8px;
    display: flex;
    flex-direction: column;
    gap: 0.15rem;
  }

  .kpi-label {
    font-size: 0.75rem;
    font-weight: 600;
    color: var(--text-muted);
    text-transform: uppercase;
  }

  .kpi-val {
    font-size: 1.2rem;
    font-weight: 700;
    font-family: var(--mono);
  }

  .kpi-val.danger {
    color: #dc2626;
  }

  .kpi-sub {
    font-size: 0.76rem;
    color: var(--text-muted);
  }

  .table-wrap {
    overflow-x: auto;
  }

  .formula-note {
    margin: 0.65rem 0 0;
    font-size: 0.8rem;
    color: var(--text-muted);
    line-height: 1.45;
  }

  .mem-history {
    margin-top: 0.85rem;
    max-height: 260px;
    overflow-y: auto;
    border: 1px solid var(--border);
    border-radius: 7px;
  }
</style>
