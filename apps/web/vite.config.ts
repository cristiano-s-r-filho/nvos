import { defineConfig, type Plugin } from 'vite';
import { svelte } from '@sveltejs/vite-plugin-svelte';
import { execFile } from 'node:child_process';
import { promisify } from 'node:util';
import fs from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import type { IncomingMessage, ServerResponse } from 'node:http';

const execFileAsync = promisify(execFile);

const REPO_ROOT = path.resolve(__dirname, '..', '..');
const SCENARIOS_DIR = path.join(REPO_ROOT, 'data', 'scenarios');
const IS_WINDOWS = process.platform === 'win32';
const NVOS_BIN_CANDIDATES = IS_WINDOWS
  ? [
      path.join(REPO_ROOT, 'build', 'apps', 'cli', 'Debug', 'nvos.exe'),
      path.join(REPO_ROOT, 'build', 'apps', 'cli', 'Release', 'nvos.exe'),
      path.join(REPO_ROOT, 'build', 'debug', 'apps', 'cli', 'nvos.exe'),
      path.join(REPO_ROOT, 'build', 'release', 'apps', 'cli', 'nvos.exe'),
      path.join(REPO_ROOT, 'build', 'apps', 'cli', 'nvos.exe'),
    ]
  : [
      path.join(REPO_ROOT, 'build', 'apps', 'cli', 'nvos'),
      path.join(REPO_ROOT, 'build', 'Release', 'apps', 'cli', 'nvos'),
      path.join(REPO_ROOT, 'build', 'release', 'apps', 'cli', 'nvos'),
      path.join(REPO_ROOT, 'build', 'Debug', 'apps', 'cli', 'nvos'),
      path.join(REPO_ROOT, 'build', 'debug', 'apps', 'cli', 'nvos'),
    ];

async function findNvosBin(): Promise<string> {
  if (process.env.NVOS_BIN) {
    await fs.access(process.env.NVOS_BIN);
    return process.env.NVOS_BIN;
  }
  for (const candidate of NVOS_BIN_CANDIDATES) {
    try {
      await fs.access(candidate);
      return candidate;
    } catch {
      // try next
    }
  }
  const hint = IS_WINDOWS
    ? '.\\scripts\\build.ps1'
    : './scripts/build.sh (ou cmake --preset default && cmake --build --preset default)';
  throw new Error(
    `Binário do simulador não encontrado (${NVOS_BIN_CANDIDATES[0]}). Compile antes executando: ${hint}`
  );
}

async function readBody(req: IncomingMessage): Promise<string> {
  return new Promise((resolve, reject) => {
    let data = '';
    req.on('data', (chunk) => {
      data += chunk;
    });
    req.on('end', () => resolve(data));
    req.on('error', reject);
  });
}

function sendJson(res: ServerResponse, status: number, payload: unknown) {
  res.statusCode = status;
  res.setHeader('Content-Type', 'application/json; charset=utf-8');
  res.end(JSON.stringify(payload));
}

async function runSimulation(
  scenarioContent: string,
  ext: '.json' | '.toml',
  overrides?: {
    scheduler?: string;
    quantum?: number;
    overhead?: number;
    diskCost?: number;
    seed?: number;
    memory?: string;
    maxTicks?: number;
  }
) {
  const bin = await findNvosBin();
  const tmpFile = path.join(
    os.tmpdir(),
    `nvos_ui_${Date.now()}_${Math.random().toString(36).slice(2)}${ext}`
  );
  await fs.writeFile(tmpFile, scenarioContent, 'utf-8');

  try {
    const args = ['run', tmpFile, '--json'];
    if (overrides?.scheduler) args.push('--scheduler', overrides.scheduler);
    if (overrides?.quantum !== undefined) args.push('--quantum', String(overrides.quantum));
    if (overrides?.overhead !== undefined) args.push('--overhead', String(overrides.overhead));
    if (overrides?.diskCost !== undefined) args.push('--disk-cost', String(overrides.diskCost));
    if (overrides?.seed !== undefined) args.push('--seed', String(overrides.seed));
    if (overrides?.memory) args.push('--memory', overrides.memory);
    if (overrides?.maxTicks !== undefined) args.push('--ticks', String(overrides.maxTicks));

    const { stdout } = await execFileAsync(bin, args, { maxBuffer: 16 * 1024 * 1024 });
    return JSON.parse(stdout);
  } finally {
    await fs.unlink(tmpFile).catch(() => {});
  }
}

function nvosBridgePlugin(): Plugin {
  return {
    name: 'nvos-cli-bridge',
    configureServer(server) {
      server.middlewares.use(async (req, res, next) => {
        if (!req.url?.startsWith('/api/')) return next();

        try {
          const url = new URL(req.url, 'http://localhost');

          if (url.pathname === '/api/scenarios' && req.method === 'GET') {
            const entries = await fs.readdir(SCENARIOS_DIR);
            const files = entries
              .filter((f) => f.endsWith('.json') || f.endsWith('.toml'))
              .sort();
            const items = await Promise.all(
              files.map(async (file) => {
                const raw = await fs.readFile(path.join(SCENARIOS_DIR, file), 'utf-8');
                let label = file;
                if (file.endsWith('.json')) {
                  try {
                    const parsed = JSON.parse(raw);
                    if (parsed.name) label = parsed.name;
                  } catch {
                    // ignore
                  }
                } else {
                  const m = raw.match(/^name\s*=\s*"([^"]+)"/m);
                  if (m) label = m[1];
                }
                return {
                  file,
                  label,
                  format: file.endsWith('.json') ? 'json' : 'toml',
                  content: raw,
                };
              })
            );
            return sendJson(res, 200, { scenarios: items });
          }

          if (url.pathname === '/api/simulate' && req.method === 'POST') {
            const body = JSON.parse(await readBody(req));
            const format: '.json' | '.toml' = body.format === 'toml' ? '.toml' : '.json';
            const content: string =
              typeof body.raw === 'string' ? body.raw : JSON.stringify(body.scenario, null, 2);
            const result = await runSimulation(content, format, body.overrides);
            return sendJson(res, 200, result);
          }

          if (url.pathname === '/api/compare' && req.method === 'POST') {
            const body = JSON.parse(await readBody(req));
            const format: '.json' | '.toml' = body.format === 'toml' ? '.toml' : '.json';
            const content: string =
              typeof body.raw === 'string' ? body.raw : JSON.stringify(body.scenario, null, 2);
            const algorithms: string[] = body.algorithms ?? [
              'FCFS',
              'SJF',
              'SRTF',
              'RoundRobin',
              'Priority',
              'EDF',
              'CFS-Sim',
              'Autoral',
              'MLFQ',
            ];
            const results = [];
            for (const alg of algorithms) {
              const sim = await runSimulation(content, format, {
                ...(body.overrides ?? {}),
                scheduler: alg,
              });
              results.push({ algorithm: alg, result: sim });
            }
            return sendJson(res, 200, { comparisons: results });
          }

          return sendJson(res, 404, { error: 'Rota não encontrada' });
        } catch (err) {
          const msg = err instanceof Error ? err.message : String(err);
          return sendJson(res, 500, { error: msg });
        }
      });
    },
  };
}

export default defineConfig({
  plugins: [svelte(), nvosBridgePlugin()],
  server: {
    port: 5173,
    strictPort: false,
  },
});
