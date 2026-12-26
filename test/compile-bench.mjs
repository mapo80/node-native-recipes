/**
 * Processor time per second of sound, in fresh processes by turns: A B C C B A, repeated. Prints the table and, with a folder, keeps the samples.
 *   node test/compile-bench.mjs [evidence/compile/<name>]
 */
import { execFileSync } from 'node:child_process';
import { mkdirSync, writeFileSync } from 'node:fs';
import { arch, cpus, loadavg, release, totalmem } from 'node:os';
import { join, resolve } from 'node:path';
import { root, run, ways } from './compile-common.mjs';

const names = Object.keys(ways), order = [...names, ...names.toReversed()], rows = [], before = loadavg()[0];
for (let turn = 0; turn < 4; turn++) for (const name of order) rows.push({ index: rows.length, name, ...run(ways[name]) });
const after = loadavg()[0];
const middle = (values) => { const s = values.toSorted((a, b) => a - b), h = s.length >> 1; return s.length % 2 ? s[h] : (s[h - 1] + s[h]) / 2; };
console.log('| Way | Runs | Median | Least | Most |\n|---|---:|---:|---:|---:|');
for (const name of names) {
  const v = rows.filter((r) => r.name === name).map((r) => r.cpuMsPerSecond);
  console.log(`| ${name} | ${v.length} | ${middle(v).toFixed(2)} | ${Math.min(...v).toFixed(2)} | ${Math.max(...v).toFixed(2)} |`);
}
console.log(`Milliseconds of processor per second of sound. One-minute load ${before.toFixed(2)} before, ${after.toFixed(2)} after.`);
if (process.argv[2]) {
  const to = resolve(root, process.argv[2]);
  mkdirSync(to, { recursive: true });
  writeFileSync(join(to, 'samples.csv'), ['index,way,cpu_ms_per_second,longest_block_ms', ...rows.map((r) => [r.index, r.name, r.cpuMsPerSecond, r.longestBlockMs ?? ''].join(','))].join('\n') + '\n');
  const compiler = execFileSync('clang', ['--version'], { encoding: 'utf8' }).split('\n')[0];
  writeFileSync(join(to, 'environment.json'), JSON.stringify({ recorded: new Date().toISOString().slice(0, 10), processor: cpus()[0].model, logicalCpus: cpus().length, memoryGiB: Math.round(totalmem() / 2 ** 30), system: `${process.platform} ${release()} ${arch()}`, node: process.version, scriptc: '0.6.0', clang: compiler, loadBefore: before, loadAfter: after }, null, 2) + '\n');
}
