import assert from 'node:assert/strict';
import test from 'node:test';
import { readFileSync, readdirSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { cases, header, order, recorded, warmup } from './image-protocol.mjs';
import { format, read, report } from './image-report.mjs';
import { stats } from './stats.mjs';

const evidence = fileURLToPath(new URL('../evidence/image', import.meta.url));
const names = Object.keys(cases);
const row = (process, name, iteration, elapsed) =>
  [process + 1, order[process] === 'A' ? 'JavaScript' : 'native', name, iteration, elapsed, elapsed, 'd'].join(',');
const rows = () => [...order].flatMap((_, process) => names.flatMap(name =>
  Array.from({ length: warmup + recorded }, (_, i) => row(process, name, i, i < warmup ? 999 : process + 1))));
const text = lines => [header.join(','), ...lines].join('\n') + '\n';

test('warm-up is dropped and each time is divided by its batch', () => {
  const group = read(text(rows())).downscale;
  assert.equal(group.JavaScript.length, 32);
  assert.equal(group.native.length, 32);
  assert.equal(Math.max(...group.JavaScript, ...group.native), 8 / cases.downscale.calls);
  assert.equal(group.JavaScript[0], 1 / cases.downscale.calls);
  assert.equal(format(1.23456), '1.235 ms');
  assert.equal(format(0.0000421), '0.042 µs');
});

test('missing rows, a changed order, another output and invalid times are rejected', () => {
  const good = rows();
  assert.throws(() => read(text(good.slice(1))));
  assert.throws(() => read(text([good[1], good[0], ...good.slice(2)])));
  assert.throws(() => read(text(good.with(5, good[5].replace('JavaScript', 'native')))));
  assert.throws(() => read(text(good.with(5, good[5].replace(/d$/, 'e')))));
  for (const time of ['0', '-1', 'NaN', '']) assert.throws(() => read(text(good.with(5, row(0, names[0], 5, time)))));
});

test('the published page is exactly what the saved samples give', () => {
  assert.equal(readFileSync(new URL('../docs/image-performance.md', import.meta.url), 'utf8'), report(evidence) + '\n');
});

test('the summary in RESULTS.md matches the samples', () => {
  const page = readFileSync(new URL('../RESULTS.md', import.meta.url), 'utf8').split('\n');
  const sessions = ['macos-arm64', 'macos-arm64-repeat', 'linux-arm64-container'].map(name => read(readFileSync(evidence + '/' + name + '/samples.csv', 'utf8')));
  for (const name of names) {
    const ratios = sessions.map(s => (stats(s[name].JavaScript).p50 / stats(s[name].native).p50).toFixed(2) + '×');
    const line = `| ${[cases[name].title, ...ratios].join(' | ')} |`;
    assert.ok(page.includes(line), line);
  }
});

test('both implementations produced one digest per case in every session', () => {
  const sessions = readdirSync(evidence).map(name => read(readFileSync(evidence + '/' + name + '/samples.csv', 'utf8')));
  for (const name of names) assert.equal(new Set(sessions.map(s => s[name].digest)).size, 1);
});
