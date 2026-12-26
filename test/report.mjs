/** Validate six reports and write Markdown to stdout. Usage: node test/report.mjs [directory]. */
import { readFileSync } from 'node:fs';
import { execFileSync } from 'node:child_process';
import { relative, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { length, passes, trials, warmup } from '../example/shared/benchmark.mjs';
import { stats, compare } from './stats.mjs';

const root = fileURLToPath(new URL('../', import.meta.url));
const dir = process.argv[2] ? resolve(process.argv[2]) : resolve(root, 'evidence');
const sources = [
  ['macOS', 'mac/result.json'],
  ['Android emulator', 'android/result.json'],
  ['iOS Simulator', 'ios-simulator/result.json'],
  ['Chromium', 'browser/chromium.json'],
  ['Firefox', 'browser/firefox.json'],
  ['WebKit', 'browser/webkit.json']
];
function readRun(dir) {
  const paths = sources.map(([,path]) => resolve(dir, path));
  execFileSync(process.execPath, [resolve(root, 'test/check.mjs'), ...paths], { stdio: ['ignore', 'pipe', 'inherit'] });
  return sources.map(([label, path], i) => {
    const { benchmark: { js, addon } } = JSON.parse(readFileSync(paths[i], 'utf8'));
    return { label, path, js: stats(js), c: addon && stats(addon), paired: addon && compare(js, addon) };
  });
}
const rows = readRun(dir);
const number = value => value.toFixed(3);
const print = console.log;
print('# Worker benchmark · observed wall time');
print();
print('Each batch scans ' + length.toLocaleString('en-US') + ' unsigned 16-bit integers ' + passes + ' times. ' +
  'The worker discards ' + warmup + ' warm-up rounds and records ' + trials + ' rounds per implementation. Lower times are better.');
print();
print('| Host | Implementation | Median (ms) | p95 (ms) | Maximum (ms) |');
print('|---|---|---:|---:|---:|');
for (const row of rows) {
  for (const [label, sample] of [['JavaScript', row.js], ['C via Node-API', row.c]]) {
    if (sample) print('| ' + [row.label, label, number(sample.p50), number(sample.p95), number(sample.max)].join(' | ') + ' |');
  }
}
print();
print('## Paired observations');
print();
print('The ratio is the median of JS time divided by C time **in each round**. Values above 1 favor C. The last column counts strict wins for C.');
print();
print('| Host | Median paired ratio | C faster in |');
print('|---|---:|---:|');
const native = rows.filter(r => r.paired);
for (const { label, paired } of native) print('| ' + label + ' | ' + paired.ratio.toFixed(2) + '× | ' + paired.wins + '/' + trials + ' |');
function chart(title, labels, values, units) {
  const limit = Math.max(...values);
  const ceiling = Math.ceil(limit * 1.15 * 10) / 10;
  print();
  print('```mermaid');
  print('xychart-beta');
  print('    title "' + title + '"');
  print('    x-axis [' + labels.map(label => '"' + label + '"').join(', ') + ']');
  print('    y-axis "' + units + '" 0 --> ' + ceiling);
  print('    bar [' + values.map(number).join(', ') + ']');
  print('```');
}
chart('Median JS time per batch', rows.map(r => r.label), rows.map(r => r.js.p50), 'Milliseconds');
const browsers = rows.filter(r => !r.paired);
chart('Browser workers · median JS time per batch', browsers.map(r => r.label), browsers.map(r => r.js.p50), 'Milliseconds');
chart('Median C time per batch including Node-API calls', native.map(r => r.label), native.map(r => r.c.p50), 'Milliseconds');
print();
print('The charts use separate vertical scales. Values include the per-call boundary checks and exclude startup, loading, message transfer, UI work and disk I/O. The phones were virtual devices. Do not rank physical devices from these results.');
print();
print('## Raw records');
print();
const prefix = relative(root, dir).replaceAll('\\', '/');
for (const { label, path } of rows) {
  if (prefix === 'evidence' || prefix === 'evidence/repeat') print('* [' + label + '](../' + prefix + '/' + path + ')');
  else print('* ' + label + ' · ' + path);
}
if (!process.argv[2]) {
  const repeat = readRun(resolve(dir, 'repeat'));
  print();
  print('## Repeat run');
  print();
  print('New processes, new virtual devices, same workload. This second session used a separate working directory on the same Mac. Each cell reports a median in ms. The raw links include all 32 rounds. A dash means a native add-on does not run in that environment.');
  print();
  print('| Host | JS run 1 | JS run 2 | C run 1 | C run 2 | Second-run paired ratio |');
  print('|---|---:|---:|---:|---:|---:|');
  for (const [i, first] of rows.entries()) {
    const second = repeat[i];
    const label = '[' + second.label + '](../evidence/repeat/' + second.path + ')';
    const nativeData = first.c ? [number(first.c.p50), number(second.c.p50), second.paired.ratio.toFixed(2) + '×'] : ['—', '—', '—'];
    print('| ' + [label, number(first.js.p50), number(second.js.p50), ...nativeData].join(' | ') + ' |');
  }
  print();
  print('To inspect the second run alone, use `node test/report.mjs evidence/repeat` from the repository root.');
}
print();
print('[Protocol and limitations](../RESULTS.md) · [Benchmark source](../example/shared/benchmark.mjs) · [Table generator](../test/report.mjs)');
