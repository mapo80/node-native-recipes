import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { stats } from './stats.mjs';

const read = file => readFileSync(new URL('../' + file, import.meta.url), 'utf8');
const notes = read('docs/case-study.md');
const row = cells => {
  const text = '| ' + cells.join(' | ') + ' |';
  assert.ok(notes.split('\n').includes(text), text);
};

// The supplied files contain only unquoted, comma-free fields.
function records(file) {
  const [header, ...lines] = read('evidence/case-study/' + file).trim().split(/\r?\n/);
  const names = header.split(',');
  return lines.map(line => {
    const cells = line.split(',');
    assert.equal(cells.length, names.length);
    return Object.fromEntries(names.map((name, i) => [name, cells[i]]));
  });
}

test('recompute every image row from the 144 measured iterations, including 16 warm-ups', () => {
  const data = records('image-work.csv');
  assert.equal(data.length, 144);
  const chart = [];
  for (const [env, title] of [['macOS', 'macOS arm64'], ['Android emulator', 'Android 15 emulator arm64']]) {
    const runs = data.filter(x => x.environment === env);
    assert.equal(runs.length, 72);
    for (const [i, x] of runs.entries()) {
      const n = Math.floor(i / 9);
      assert.equal(+x.process, n + 1);
      assert.equal(+x.iteration, i % 9);
      assert.equal(x.implementation, 'ABBABAAB'[n] === 'A' ? 'Wasm + JS' : 'native');
    }
    for (const kind of ['Wasm + JS', 'native']) {
      const sample = runs.filter(x => x.implementation === kind && +x.iteration > 0);
      assert.equal(sample.length, 32);
      const cpu = stats(sample.map(x => +x.cpu_ms)), wall = stats(sample.map(x => +x.wall_ms));
      chart.push(cpu.p50.toFixed(2));
      row([title, kind === 'native' ? 'Native' : kind, ...[cpu.p50, wall.p50, wall.p95, wall.max].map(n => n.toFixed(2))]);
    }
  }
  assert.ok(notes.includes('bar [' + chart.join(', ') + ']'));
});

test('each simulator comparison uses four separate runs in A B B A order', () => {
  const data = records('simulator.csv');
  const groups = [
    ['HUD', 'JavaScript', 'native', 'Drawing loops in JS', 'Drawing loops via Node-API'],
    ['compiler', '2 threads', '4 threads', 'Two compiler threads', 'Four compiler threads'],
    ['Metal', 'source', 'library', 'Metal source', 'Bundled Metal IR']
  ];
  assert.equal(data.length, 4 * groups.length);
  for (const [key, a, b, titleA, titleB] of groups) {
    const runs = data.filter(x => x.series === key);
    assert.deepEqual(runs.map(x => x.implementation), [a, b, b, a]);
    for (const [i, x] of runs.entries()) {
      assert.equal(+x.trial, i + 1);
      assert.equal(+x.window_s, 8);
      assert.ok(+x.frames > 0 && +x.over_50_ms <= +x.over_20_ms);
      assert.ok(+x.p95_frame_ms <= +x.p99_frame_ms && +x.p99_frame_ms <= +x.max_frame_ms);
      row([x.implementation === a ? titleA : titleB, ['A1', 'B1', 'B2', 'A2'][i], (+x.grid_ms / 1000).toFixed(3), x.start_load_1m, (+x.p95_frame_ms).toFixed(2)]);
    }
    if (key === 'Metal') {
      const mean = kind => runs.filter(x => x.implementation === kind).reduce((sum, x) => sum + +x.grid_ms, 0) / 2000;
      assert.ok(notes.includes('bar [' + runs.map(x => (+x.grid_ms / 1000).toFixed(3)).join(', ') + ']'));
      assert.ok(notes.includes((100 * (1 - mean(b) / mean(a))).toFixed(1) + '%'));
    }
  }
});

test('trace separates 87 distinct sources from 104 library calls and 52 pipeline states', () => {
  const traces = records('metal-phases.csv');
  assert.equal(traces.length, 260);
  const calls = traces.filter(x => x.phase === 'library');
  assert.equal(new Set(calls.map(x => x.source_group)).size, 87);
  for (const [phase, n, total] of [['translate', 104, 284], ['library', 104, 18022], ['pipeline', 52, 1922]]) {
    const group = traces.filter(x => x.phase === phase);
    assert.equal(group.length, n);
    assert.ok(group.every(x => +x.elapsed_ms >= 0));
    assert.equal(Math.round(group.reduce((sum, x) => sum + +x.elapsed_ms, 0)), total);
  }
});

test('full simulator series includes all three complete runs and the median ready time', () => {
  const full = records('full-runs.csv');
  assert.deepEqual(full.map(x => +x.trial), [1, 2, 3]);
  for (const x of full) {
    assert.ok(+x.race_s >= 60 && +x.race_s < 130);
    assert.ok(+x.frames >= 1000 && +x.over_50_ms <= +x.over_20_ms);
    assert.ok(+x.p50_ms <= +x.p95_ms && +x.p95_ms <= +x.p99_ms && +x.p99_ms <= +x.max_ms);
    assert.ok(+x.prebuild_load_1m >= 0 && +x.prebuild_load_1m < 10);
    row([x.trial, x.prebuild_load_1m, x.launch_load_1m, (+x.grid_ms / 1000).toFixed(3), x.race_s, x.frames,
      (+x.p95_ms).toFixed(2), (+x.p99_ms).toFixed(2), x.over_20_ms, x.over_50_ms, x.peak_rss_mb]);
  }
  const median = stats(full.map(x => +x.grid_ms)).p50 / 1000;
  assert.ok(notes.includes('was **' + median.toFixed(3) + ' s**'));
});

test('the first three timings remain available with their failed visual controls', () => {
  const first = records('initial-runs.csv');
  assert.deepEqual(first.map(x => +x.grid_ms), [11391, 9805, 8443]);
  assert.ok(notes.includes('initial-runs.csv'));
  assert.ok(notes.includes('12 of 18'));
  assert.ok(notes.includes('9.805 s'));
});

test('Apple package measurements distinguish SDK, target and bundle type', () => {
  const apple = records('apple-packaging.csv');
  assert.deepEqual(apple.map(x => [x.sdk_target, x.kind, x.texture_format]), [
    ['simulator', 'trial', 'ETC2'], ['device', 'app', 'ASTC'],
  ]);
  assert.equal(new Set(apple.map(x => x.metal_bytes)).size, 2);
  for (const x of apple) {
    assert.equal(x.minimum_os, '16.4');
    assert.equal(+x.frameworks, 7);
    assert.equal(+x.metal_libraries, 87);
    assert.ok(+x.metal_bytes > 0 && +x.regular_file_bytes > +x.metal_bytes);
    row([x.sdk_target, x.kind, x.minimum_os, x.frameworks, x.metal_libraries, x.metal_bytes, x.texture_format, x.regular_file_bytes]);
  }
});

test('the installed-build comparison alternates in the declared order and excludes no trial', () => {
  const values = records('installed-runs.csv');
  assert.deepEqual(values.map(x => x.run), ['A1', 'B1', 'B2', 'A2', 'A3', 'B3']);
  for (const x of values) {
    assert.equal(+x.window_s, 8);
    assert.ok(+x.frames >= 100);
    row([x.run, x.start_load_1m, x.end_load_1m, (+x.grid_ms / 1000).toFixed(3),
      (+x.p95_frame_ms).toFixed(2), (+x.p99_frame_ms).toFixed(2)]);
  }
  const median = letter => stats(values.filter(x => x.run[0] === letter).map(x => +x.grid_ms)).p50 / 1000;
  const a = median('A'), b = median('B');
  const summary = '**' + a.toFixed(3) + ' s** for A and **' + b.toFixed(3) + ' s** for B';
  assert.ok(notes.includes(summary));
  assert.ok(notes.includes((100 * (1 - b / a)).toFixed(1) + '%'));
  assert.ok(notes.includes('bar [' + values.map(x => (+x.grid_ms / 1000).toFixed(3)).join(', ') + ']'));
});

test('keep the first visually valid series and its frame pacing anomalies', () => {
  const values = records('consecutive.csv');
  assert.deepEqual(values.map(x => +x.grid_ms), [7418, 11049, 11547]);
  assert.equal(stats(values.map(x => +x.grid_ms)).p50, 11049);
  assert.ok(notes.includes('consecutive.csv') && notes.includes('11.049 s'));
  for (const x of values) {
    row([x.trial, x.launch_load_1m, (+x.grid_ms / 1000).toFixed(3), x.race_s, x.frames,
      (+x.p95_ms).toFixed(2), (+x.p99_ms).toFixed(2), x.over_20_ms, x.over_50_ms, x.peak_rss_mb]);
  }
});

test('stroke timing keeps the validation run separate from the four timed installations', () => {
  const values = records('strokes.csv');
  assert.deepEqual(values.map(x => x.mode), ['verify', 'JS', 'native', 'native', 'JS']);
  for (const [i, x] of values.entries()) {
    assert.equal(+x.calls, 255);
    assert.equal(+x.pixels, 3158595);
    assert.equal(+x.window_s, 8);
    assert.ok(+x.coverage_ms > 0 && +x.grid_ms > +x.coverage_ms);
    if (!i) continue;
    row([['A1', 'B1', 'B2', 'A2'][i - 1], x.mode, x.start_load_1m, x.end_load_1m,
      (+x.coverage_ms).toFixed(2), (+x.grid_ms / 1000).toFixed(3)]);
  }
  const median = mode => stats(values.filter(x => x.mode === mode).map(x => +x.grid_ms)).p50;
  assert.ok(notes.includes('**' + ((median('JS') - median('native')) / 1000).toFixed(3) + ' s**'));
});

test('the last application comparison includes all installations of the integrated build', () => {
  const runs = records('final-installations.csv');
  assert.deepEqual(runs.map(x => x.run), ['A1', 'B1', 'B2', 'A2', 'A3', 'B3']);
  const ms = k => stats(runs.filter(x => x.run[0] === k).map(x => +x.grid_ms)).p50;
  assert.ok(notes.includes('**' + (ms('A') / 1000).toFixed(3) + ' s** for the original build and **' + (ms('B') / 1000).toFixed(3) + ' s** for the integrated build'));
  assert.ok(notes.includes((100 * (1 - ms('B') / ms('A'))).toFixed(1) + '%'));
  const seconds = k => (ms(k) / 1000).toFixed(3);
  assert.ok(read('README.md').includes('**' + seconds('A') + ' to ' + seconds('B') + ' seconds**'));
  for (const x of runs) {
    assert.equal(+x.window_s, 8);
    assert.ok(+x.frames >= 100 && +x.p95_frame_ms <= +x.p99_frame_ms && +x.p99_frame_ms <= +x.max_frame_ms);
    assert.ok(+x.over_50_ms <= +x.over_20_ms);
    row([x.run, x.start_load_1m, x.end_load_1m, (+x.grid_ms / 1000).toFixed(3),
      (+x.p95_frame_ms).toFixed(2), (+x.p99_frame_ms).toFixed(2)]);
  }
});

test('desktop and browser comparisons retain every screen and its applicable threshold', () => {
  const values = records('desktop-browser.csv');
  assert.ok(values.length > 0);
  assert.deepEqual(values.map(x => +x.sample), values.map((_, i) => i + 1));
  assert.ok(values.every(x => +x.strong_pct <= +x.seen_pct && +x.seen_pct <= +x.limit_pct));
  const live = values.filter(x => x.corner_pct !== '');
  assert.ok(live.length > 0 && live.length < values.length);
  assert.ok(live.every(x => +x.corner_pct <= 1.2 && +x.limit_pct === 0.3));
  assert.ok(values.filter(x => x.has_state === '1').length >= live.length);
  for (const [label, group, key, upper] of [
    ['All screens', values, 'seen_pct', 'Screen-specific'],
    ['Live race', live, 'seen_pct', '0.30%'],
    ['Live race corner', live, 'corner_pct', '1.20%']
  ]) {
    const points = group.map(x => Math.round(+x[key] * 100)).sort((a, b) => a - b);
    const middle = Math.floor(points.length / 2);
    const median = Math.round((points[middle] + points[Math.floor((points.length - 1) / 2)]) / 2);
    row([label, String(group.length), (median / 100).toFixed(2), (points.at(-1) / 100).toFixed(2), upper]);
  }
});

test('the fresh simulator chart, threshold count and report use the recorded end-to-end times', () => {
  const values = records('full-runs.csv').map(x => +x.grid_ms);
  const median = stats(values).p50;
  assert.ok(notes.includes('bar [' + values.map(n => (n / 1000).toFixed(3)).join(', ') + ']'));
  assert.ok(notes.includes('line [10, 10, 10]'));
  assert.ok(notes.includes('**' + values.filter(x => x < 10000).length + ' of 3**'));
  assert.ok(read('RESULTS.md').includes('3 full runs on new simulators | ' + (median / 1000).toFixed(3) + ' s |'));
});
