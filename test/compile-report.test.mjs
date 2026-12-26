/** The tables of docs/compile.md and RESULTS.md say what the kept samples say. */
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import test from 'node:test';

const root = resolve(import.meta.dirname, '..');
const read = (path) => readFileSync(join(root, path), 'utf8');
const rows = (name) => { const [head, ...lines] = read(`evidence/compile/${name}/samples.csv`).trim().split('\n').map((l) => l.split(',')); return lines.map((l) => Object.fromEntries(head.map((h, i) => [h, l[i]]))); };
const cells = (list) => { const s = list.map((r) => Number(r.cpu_ms_per_second)).toSorted((a, b) => a - b), h = s.length >> 1; const m = s.length % 2 ? s[h] : (s[h - 1] + s[h]) / 2; return `${m.toFixed(1)} (${s[0].toFixed(1)} to ${s.at(-1).toFixed(1)})`; };
const mac = rows('macos-arm64'), tablet = rows('android-tablet');
const table = ['| Where | Node.js without a JIT | Node.js with a JIT | Compiled | Runs of each |', '|---|---:|---:|---:|---:|', ...[
  ['Apple M2 Pro', mac], ['Android tablet, fast cores', tablet.filter((r) => r.cores === 'fast')], ['Android tablet, slow cores', tablet.filter((r) => r.cores === 'slow')],
].map(([name, list]) => { const of = (way) => list.filter((r) => r.way === way); const lists = ['node-jitless', 'node-jit', 'compiled'].map(of); return `| ${name} | ${lists.map((l) => (l.length ? cells(l) : 'not run')).join(' | ')} | ${[...new Set(lists.map((l) => l.length).filter(Boolean))].join(' and ')} |`; })].join('\n');
for (const page of ['docs/compile.md', 'RESULTS.md']) test(`${page} has the table of the kept samples`, () => assert.ok(read(page).includes(table), `expected:\n${table}`));
