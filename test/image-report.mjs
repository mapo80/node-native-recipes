// node test/image-report.mjs [evidence folder] prints docs/image-performance.md.
import assert from 'node:assert/strict';
import { readFileSync, readdirSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { stats } from './stats.mjs';
import { cases, header, order, recorded, warmup } from './image-protocol.mjs';

/** Validate every row against the protocol. Return the recorded samples per call, grouped by case. */
export function read(text) {
  const [first, ...lines] = text.trim().split('\n');
  assert.equal(first, header.join(','));
  const names = Object.keys(cases), rounds = warmup + recorded;
  assert.equal(lines.length, order.length * names.length * rounds, 'Unexpected number of samples');
  const groups = Object.fromEntries(names.map(name => [name, { JavaScript: [], native: [], cpu: { JavaScript: [], native: [] }, digest: undefined }]));
  for (const [index, line] of lines.entries()) {
    const [process, implementation, name, iteration, elapsed, cpu, digest] = line.split(',');
    const slot = Math.floor(index / (names.length * rounds));
    assert.equal(+process, slot + 1);
    assert.equal(implementation, order[slot] === 'A' ? 'JavaScript' : 'native');
    assert.equal(name, names[Math.floor(index / rounds) % names.length]);
    assert.equal(+iteration, index % rounds);
    assert.ok(+elapsed > 0 && +cpu > 0);
    const group = groups[name];
    group.digest ??= digest;
    assert.equal(digest, group.digest, 'Different output for ' + name);
    if (+iteration < warmup) continue;
    group[implementation].push(+elapsed / cases[name].calls);
    group.cpu[implementation].push(+cpu / cases[name].calls);
  }
  return groups;
}

export const format = ms => ms < 0.01 ? (ms * 1000).toFixed(3) + ' µs' : ms.toFixed(3) + ' ms';

function section(folder, name) {
  const groups = read(readFileSync(join(folder, name, 'samples.csv'), 'utf8'));
  const env = JSON.parse(readFileSync(join(folder, name, 'environment.json'), 'utf8'));
  const out = [`## ${name}`, '',
    `${env.note ? env.note + '. ' : ''}${env.cpu === 'unknown' ? 'Processor name not reported' : env.cpu}, ${env.threads} logical CPUs, ${env.memoryGiB} GiB, ${env.platform} ${env.release} ${env.arch}, Node.js ${env.node}. Recorded ${env.date}. ${env.build[1].replace(/^tools /, 'Built with ')}. One-minute load ${env.loadBefore} before and ${env.loadAfter} after.`, '',
    '| Work per call | Implementation | Median elapsed | p95 elapsed | Maximum | Median CPU |', '|---|---|---:|---:|---:|---:|'];
  const ratios = [];
  for (const [key, { title }] of Object.entries(cases)) {
    const group = groups[key];
    for (const kind of ['JavaScript', 'native']) {
      const time = stats(group[kind]);
      out.push(`| ${title} | ${kind === 'native' ? 'C++ via Node-API' : kind} | ${format(time.p50)} | ${format(time.p95)} | ${format(time.max)} | ${format(stats(group.cpu[kind]).p50)} |`);
    }
    ratios.push([title, stats(group.JavaScript).p50 / stats(group.native).p50]);
  }
  out.push('', '| Work per call | JavaScript median ÷ C++ median |', '|---|---:|', ...ratios.map(([title, ratio]) => `| ${title} | ${ratio.toFixed(2)}× |`), '',
    `[Raw samples](../evidence/image/${name}/samples.csv) · [Environment](../evidence/image/${name}/environment.json)`, '');
  return out;
}

export function report(folder) {
  const names = readdirSync(folder, { withFileTypes: true }).filter(x => x.isDirectory()).map(x => x.name).sort();
  assert.ok(names.length > 0);
  return ['# Image add-on benchmark · observed times', '',
    `Eight fresh processes per run in the order ${[...order].join(' ')}. A is [the JavaScript implementation](../example/image/reference.mjs), B is [the C++ core](../example/image/core/image.cpp) called through Node-API. Each process runs every case ${warmup + recorded} times. The first ${warmup} are warm-up and stay in the CSV. The tables use the other ${recorded}, which gives ${recorded * order.length / 2} samples per implementation.`, '',
    `One sample times a batch of calls. The tables divide by the batch size. ${Object.values(cases).map(c => `${c.title}: ${c.calls.toLocaleString('en-US')} calls`).join('; ')}. Ratios above 1 favor C++. Every sample of a case produced the same output digest in both implementations.`, '',
    ...names.flatMap(name => section(folder, name)),
    'Argument checks, result allocation and the Node-API call are inside the timed interval. Input creation, library loading, process startup and hashing are outside. The median is the mean of the two middle values and p95 is the nearest rank.', '',
    '[Protocol and limitations](../RESULTS.md#5-image-add-on) · [How to build and measure](image.md) · [Runner](../test/image-bench.mjs) · [Report generator](../test/image-report.mjs)'].join('\n');
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  console.log(report(process.argv[2] ?? fileURLToPath(new URL('../evidence/image', import.meta.url))));
}
