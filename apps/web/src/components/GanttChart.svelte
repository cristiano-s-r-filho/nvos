<script lang="ts">
  import { onDestroy } from 'svelte';
  import type { SimulationResult, TickSnapshot } from '../types';

  export let result: SimulationResult;

  let currentStep = 0;
  let playing = false;
  let delayMs = 200;
  let timer: ReturnType<typeof setInterval> | null = null;
  let svgEl: SVGSVGElement | null = null;

  $: totalTicks = result.timeline.length;
  $: if (currentStep > totalTicks) {
    currentStep = totalTicks;
  }

  // Quando um novo resultado chega, mostra tudo por padrão (ou usuário pode dar Reset/Play)
  $: if (result) {
    stopPlay();
    currentStep = result.timeline.length;
  }

  function stopPlay() {
    playing = false;
    if (timer) {
      clearInterval(timer);
      timer = null;
    }
  }

  function togglePlay() {
    if (playing) {
      stopPlay();
      return;
    }
    if (currentStep >= totalTicks) {
      currentStep = 0;
    }
    playing = true;
    timer = setInterval(() => {
      if (currentStep < totalTicks) {
        currentStep += 1;
      } else {
        stopPlay();
      }
    }, delayMs);
  }

  function onDelayChange() {
    if (playing) {
      stopPlay();
      togglePlay();
    }
  }

  function stepBack() {
    stopPlay();
    if (currentStep > 0) currentStep -= 1;
  }

  function stepForward() {
    stopPlay();
    if (currentStep < totalTicks) currentStep += 1;
  }

  function resetStep() {
    stopPlay();
    currentStep = 0;
  }

  function jumpToEnd() {
    stopPlay();
    currentStep = totalTicks;
  }

  onDestroy(stopPlay);

  $: visibleTimeline = result.timeline.slice(0, currentStep);
  $: activeSnap =
    currentStep > 0 ? result.timeline[currentStep - 1] : (null as TickSnapshot | null);

  $: maxChartTicks = Math.max(
    totalTicks,
    ...result.process_metrics.map((p) => p.deadline ?? 0),
    1
  );
  $: cellW = maxChartTicks <= 25 ? 32 : maxChartTicks <= 50 ? 22 : 16;
  $: labelW = 115;
  $: rowH = 34;
  $: headerH = 26;
  $: svgWidth = labelW + maxChartTicks * cellW + 24;
  // +1 linha no topo para faixa global de CPU / Sobrecarga
  $: svgHeight = headerH + (result.process_metrics.length + 1) * rowH + 16;

  function pidName(pid: number | null): string {
    if (pid === null) return '-';
    const found = result.process_metrics.find((p) => p.pid === pid);
    return found ? `${found.name} (#${pid})` : `PID ${pid}`;
  }

  function isPidPastDeadline(pid: number | null, tick: number): boolean {
    if (pid === null) return false;
    const found = result.process_metrics.find((p) => p.pid === pid);
    return Boolean(found && found.deadline !== null && tick >= found.deadline);
  }

  function sanitizeSlug(raw: string): string {
    return raw.replace(/[^a-zA-Z0-9_-]+/g, '_');
  }

  function buildStandaloneSvgString(): string | null {
    if (!svgEl) return null;
    const clone = svgEl.cloneNode(true) as SVGSVGElement;
    clone.setAttribute('xmlns', 'http://www.w3.org/2000/svg');
    const styleEl = document.createElementNS('http://www.w3.org/2000/svg', 'style');
    styleEl.textContent = `
      .axis-text { font-family: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace; font-size: 10px; fill: #64748b; }
      .row-label { font-family: system-ui, -apple-system, sans-serif; font-size: 12px; font-weight: 600; fill: #1e293b; }
      .row-label.strong { font-weight: 700; fill: #0f172a; }
      .cell-text-light { font-family: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace; font-size: 10px; font-weight: 700; fill: #ffffff; }
    `;
    clone.insertBefore(styleEl, clone.firstChild);
    return new XMLSerializer().serializeToString(clone);
  }

  function exportGanttSvg() {
    const svgData = buildStandaloneSvgString();
    if (!svgData) return;
    const blob = new Blob([svgData], { type: 'image/svg+xml;charset=utf-8' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `gantt_${sanitizeSlug(result.algorithms.cpu_scheduler)}.svg`;
    a.click();
    URL.revokeObjectURL(url);
  }

  function exportGanttPng() {
    const svgData = buildStandaloneSvgString();
    if (!svgData) return;
    const scale = 2;
    const svgBlob = new Blob([svgData], { type: 'image/svg+xml;charset=utf-8' });
    const url = URL.createObjectURL(svgBlob);
    const img = new Image();
    img.onload = () => {
      const canvas = document.createElement('canvas');
      canvas.width = svgWidth * scale;
      canvas.height = svgHeight * scale;
      const ctx = canvas.getContext('2d');
      if (ctx) {
        ctx.fillStyle = '#ffffff';
        ctx.fillRect(0, 0, canvas.width, canvas.height);
        ctx.scale(scale, scale);
        ctx.drawImage(img, 0, 0);
        canvas.toBlob((pngBlob) => {
          if (!pngBlob) return;
          const pngUrl = URL.createObjectURL(pngBlob);
          const a = document.createElement('a');
          a.href = pngUrl;
          a.download = `gantt_${sanitizeSlug(result.algorithms.cpu_scheduler)}.png`;
          a.click();
          URL.revokeObjectURL(pngUrl);
        }, 'image/png');
      }
      URL.revokeObjectURL(url);
    };
    img.src = url;
  }

  function cellColorForProcess(
    snap: TickSnapshot,
    procPid: number,
    deadline: number | null
  ): { fill: string; label: string } | null {
    if (snap.running_pid === procPid) {
      const missed = deadline !== null && snap.tick >= deadline;
      return {
        fill: missed ? '#94a3b8' : '#22c55e',
        label: missed ? 'Executando (Deadline estourado)' : 'Executando',
      };
    }
    if (snap.blocked_pids.includes(procPid) || snap.sleeping_pids.includes(procPid)) {
      return { fill: '#f59e0b', label: 'Bloqueado (I/O / Page Fault / Sleep)' };
    }
    if (snap.ready_pids.includes(procPid)) {
      return { fill: '#dbeafe', label: 'Pronto (Aguardando na fila)' };
    }
    return null;
  }
</script>

<section class="card">
  <div class="card-header">
    <div>
      <h2 class="card-title">
        Gráfico de Gantt &amp; Modo Passo-a-Passo
        <span class="badge badge-neutral mono">{result.algorithms.cpu_scheduler}</span>
      </h2>
      <p class="subtitle">
        Clique nos controles ou arraste o cursor para inspecionar a fila de prontos, bloqueios e trocas de contexto.
      </p>
    </div>

    <div class="legend">
      <span class="leg-item"><span class="swatch" style="background:#22c55e"></span>Execução</span>
      <span class="leg-item"><span class="swatch" style="background:#ef4444"></span>Sobrecarga</span>
      <span class="leg-item"><span class="swatch" style="background:#94a3b8"></span>Estouro Deadline</span>
      <span class="leg-item"><span class="swatch" style="background:#f59e0b"></span>Bloqueado</span>
      <span class="leg-item"><span class="swatch" style="background:#dbeafe"></span>Pronto</span>
      <span class="leg-item"><span class="dl-sample"></span>Deadline</span>
    </div>
  </div>

  <!-- Controles VCR -->
  <div class="vcr-bar">
    <div class="vcr-buttons">
      <button class="btn btn-sm" type="button" on:click={resetStep} title="Início">⏮ Início</button>
      <button class="btn btn-sm" type="button" on:click={stepBack} disabled={currentStep <= 0}>
        ◀ Passo
      </button>
      <button class="btn btn-sm btn-primary" type="button" on:click={togglePlay}>
        {playing ? '⏸ Pausar' : '▶ Play'}
      </button>
      <button
        class="btn btn-sm"
        type="button"
        on:click={stepForward}
        disabled={currentStep >= totalTicks}
      >
        Passo ▶
      </button>
      <button class="btn btn-sm" type="button" on:click={jumpToEnd} title="Fim">⏭ Fim</button>
    </div>

    <div class="vcr-slider">
      <input
        type="range"
        min="0"
        max={totalTicks}
        bind:value={currentStep}
        on:input={stopPlay}
        aria-label="Tick atual"
      />
      <span class="mono tick-counter">Tick {currentStep} / {totalTicks}</span>
    </div>

    <label class="delay-control">
      <span>Delay:</span>
      <select bind:value={delayMs} on:change={onDelayChange}>
        <option value={60}>60 ms</option>
        <option value={150}>150 ms</option>
        <option value={300}>300 ms</option>
        <option value={600}>600 ms</option>
      </select>
    </label>

    <div class="export-buttons">
      <button class="btn btn-sm" type="button" on:click={exportGanttSvg} title="Baixar SVG vetorial">
        Exportar Gantt SVG
      </button>
      <button class="btn btn-sm" type="button" on:click={exportGanttPng} title="Baixar PNG 2x para relatório">
        Exportar Gantt PNG
      </button>
    </div>
  </div>

  <!-- SVG Gantt -->
  <div class="gantt-scroll">
    <svg bind:this={svgEl} width={svgWidth} height={svgHeight} class="gantt-svg">
      <rect x="0" y="0" width={svgWidth} height={svgHeight} fill="#ffffff" />
      <!-- Eixo de tempo -->
      {#each Array(maxChartTicks + 1) as _, t}
        {@const x = labelW + t * cellW}
        <line x1={x} y1={headerH} x2={x} y2={svgHeight - 8} stroke="#f1f5f9" stroke-width="1" />
        {#if t % (maxChartTicks > 40 ? 5 : maxChartTicks > 20 ? 2 : 1) === 0}
          <text x={x + 2} y={16} class="axis-text">{t}</text>
        {/if}
      {/each}

      <!-- Faixa 0: CPU / Sobrecarga Global -->
      <text x={8} y={headerH + 21} class="row-label strong">CPU / Contexto</text>
      <line
        x1={0}
        y1={headerH + rowH}
        x2={svgWidth}
        y2={headerH + rowH}
        stroke="#e2e8f0"
        stroke-width="1"
      />
      {#each visibleTimeline as snap}
        {@const x = labelW + snap.tick * cellW}
        {#if snap.is_context_switch}
          <rect
            x={x + 1}
            y={headerH + 5}
            width={Math.max(cellW - 2, 4)}
            height={rowH - 10}
            rx="3"
            fill="#ef4444"
          >
            <title>Tick {snap.tick}: Sobrecarga de troca de contexto</title>
          </rect>
          {#if cellW >= 18}
            <text x={x + cellW / 2} y={headerH + 21} text-anchor="middle" class="cell-text-light">
              X
            </text>
          {/if}
        {:else if snap.running_pid !== null}
          {@const cpuMissed = isPidPastDeadline(snap.running_pid, snap.tick)}
          <rect
            x={x + 1}
            y={headerH + 5}
            width={Math.max(cellW - 2, 4)}
            height={rowH - 10}
            rx="3"
            fill={cpuMissed ? '#94a3b8' : '#22c55e'}
          >
            <title>
              Tick {snap.tick}: {pidName(snap.running_pid)}{cpuMissed ? ' (Deadline estourado)' : ''}
            </title>
          </rect>
          {#if cellW >= 18}
            <text x={x + cellW / 2} y={headerH + 21} text-anchor="middle" class="cell-text-light">
              P{snap.running_pid}
            </text>
          {/if}
        {:else}
          <rect
            x={x + 1}
            y={headerH + 5}
            width={Math.max(cellW - 2, 4)}
            height={rowH - 10}
            rx="3"
            fill="#f1f5f9"
          >
            <title>Tick {snap.tick}: CPU Ociosa</title>
          </rect>
        {/if}
      {/each}

      <!-- Faixas por Processo -->
      {#each result.process_metrics as proc, rowIdx}
        {@const y = headerH + (rowIdx + 1) * rowH}
        <text x={8} y={y + 21} class="row-label">{proc.name}</text>
        <line x1={0} y1={y + rowH} x2={svgWidth} y2={y + rowH} stroke="#f1f5f9" stroke-width="1" />

        {#each visibleTimeline as snap}
          {@const cell = cellColorForProcess(snap, proc.pid, proc.deadline)}
          {#if cell}
            <rect
              x={labelW + snap.tick * cellW + 1}
              y={y + 5}
              width={Math.max(cellW - 2, 4)}
              height={rowH - 10}
              rx="3"
              fill={cell.fill}
            >
              <title>Tick {snap.tick} — {proc.name}: {cell.label}</title>
            </rect>
          {/if}
        {/each}

        <!-- Linha vertical tracejada de deadline absoluto -->
        {#if proc.deadline !== null}
          {@const dlX = labelW + proc.deadline * cellW}
          <line
            x1={dlX}
            y1={y + 2}
            x2={dlX}
            y2={y + rowH - 2}
            stroke="#dc2626"
            stroke-width="2"
            stroke-dasharray="4 3"
          >
            <title>{proc.name} — Deadline absoluto: {proc.deadline}</title>
          </line>
        {/if}
      {/each}

      <!-- Cursor vertical do tick atual -->
      {#if currentStep > 0}
        {@const curX = labelW + currentStep * cellW}
        <line x1={curX} y1={headerH} x2={curX} y2={svgHeight - 8} stroke="#2563eb" stroke-width="2" />
      {/if}
    </svg>
  </div>

  <!-- Inspetor do Tick Atual -->
  {#if activeSnap}
    <div class="tick-inspector">
      <div class="inspector-row">
        <span class="mono"><strong>Tick {activeSnap.tick}:</strong></span>
        {#if activeSnap.is_context_switch}
          <span class="badge badge-miss">Sobrecarga de Troca de Contexto</span>
        {:else if activeSnap.running_pid !== null}
          <span class="badge badge-ok">Em execução: {pidName(activeSnap.running_pid)}</span>
        {:else}
          <span class="badge badge-neutral">CPU Ociosa</span>
        {/if}

        <span class="queue-pill">
          <strong>Prontos:</strong>
          {activeSnap.ready_pids.length ? activeSnap.ready_pids.map(pidName).join(', ') : 'nenhum'}
        </span>
        <span class="queue-pill">
          <strong>Bloqueados:</strong>
          {activeSnap.blocked_pids.length + activeSnap.sleeping_pids.length > 0
            ? [...activeSnap.blocked_pids, ...activeSnap.sleeping_pids].map(pidName).join(', ')
            : 'nenhum'}
        </span>
      </div>

      {#if activeSnap.events.length > 0}
        <ul class="event-list">
          {#each activeSnap.events as ev}
            <li class="mono">{ev}</li>
          {/each}
        </ul>
      {/if}
    </div>
  {/if}
</section>

<style>
  .subtitle {
    margin: 0.15rem 0 0;
    font-size: 0.84rem;
    color: var(--text-muted);
  }

  .legend {
    display: flex;
    flex-wrap: wrap;
    gap: 0.65rem;
    font-size: 0.78rem;
    color: var(--text-muted);
  }

  .leg-item {
    display: inline-flex;
    align-items: center;
    gap: 0.3rem;
  }

  .swatch {
    width: 11px;
    height: 11px;
    border-radius: 3px;
    display: inline-block;
  }

  .dl-sample {
    width: 0;
    height: 13px;
    border-left: 2px dashed #dc2626;
    display: inline-block;
  }

  .vcr-bar {
    display: flex;
    align-items: center;
    gap: 0.85rem;
    padding: 0.55rem 0.75rem;
    background: var(--surface-alt);
    border-radius: 8px;
    margin-bottom: 0.85rem;
    flex-wrap: wrap;
  }

  .vcr-buttons {
    display: flex;
    gap: 0.35rem;
    flex-wrap: wrap;
  }

  .vcr-slider {
    flex: 1;
    min-width: 180px;
    display: flex;
    align-items: center;
    gap: 0.65rem;
  }

  .vcr-slider input[type='range'] {
    flex: 1;
  }

  .tick-counter {
    font-size: 0.82rem;
    font-weight: 600;
    min-width: 90px;
    text-align: right;
  }

  .delay-control {
    display: inline-flex;
    align-items: center;
    gap: 0.35rem;
    font-size: 0.82rem;
    color: var(--text-muted);
  }

  .delay-control select {
    padding: 0.25rem 0.4rem;
    border-radius: 5px;
    border: 1px solid var(--border);
    background: var(--surface);
  }

  .export-buttons {
    display: inline-flex;
    gap: 0.35rem;
    flex-wrap: wrap;
  }

  .gantt-scroll {
    overflow-x: auto;
    border: 1px solid var(--border);
    border-radius: 8px;
    background: #ffffff;
  }

  .gantt-svg {
    display: block;
  }

  .axis-text {
    font-family: var(--mono);
    font-size: 10px;
    fill: #64748b;
  }

  .row-label {
    font-size: 12px;
    font-weight: 550;
    fill: #1e293b;
  }

  .row-label.strong {
    font-weight: 700;
    fill: #0f172a;
  }

  .cell-text-light {
    font-family: var(--mono);
    font-size: 10px;
    font-weight: 700;
    fill: #ffffff;
    pointer-events: none;
  }

  .tick-inspector {
    margin-top: 0.75rem;
    padding: 0.65rem 0.85rem;
    background: #f8fafc;
    border: 1px solid var(--border);
    border-radius: 8px;
    font-size: 0.84rem;
  }

  .inspector-row {
    display: flex;
    flex-wrap: wrap;
    align-items: center;
    gap: 0.75rem;
  }

  .queue-pill {
    color: var(--text-muted);
  }

  .event-list {
    margin: 0.45rem 0 0;
    padding-left: 1.2rem;
    font-size: 0.79rem;
    color: #334155;
  }
</style>
