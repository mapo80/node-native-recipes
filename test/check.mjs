import assert from 'node:assert/strict';
import test from 'node:test';
import { readFileSync } from 'node:fs';
import { basename, dirname } from 'node:path';
import { trials } from '../example/shared/benchmark.mjs';
import { summarize, sample } from '../example/shared/measure.mjs';
test('the same independent sample in Node and a browser worker', () => {
  const values = sample();
  const expected = [...values].sort((a,b) => a-b);
  const original = values.slice();
  assert.equal(values.length, 600);
  assert.deepEqual(summarize(values), { frames: 600, p50: expected[299], p95: expected[569], p99: expected[593], over20: expected.filter(n=>n>20).length });
  assert.deepEqual(original, values);
  assert.deepEqual(summarize(Uint16Array.of(20,21,5)), { frames: 3, p50: 20, p95: 21, p99: 21, over20: 1 });
  assert.throws(() => summarize(new Uint16Array()), RangeError);
});
const targets = new Map([
  ['mac', 'darwin'], ['android', 'android'], ['ios-simulator', 'ios'], ['browser', 'browser']
]);
const expectedVersion = 'v' + readFileSync(new URL('../.node-version', import.meta.url), 'utf8').trim();

function check(data, host) {
  assert.ok(targets.has(host), 'Unexpected test target ' + host);
  assert.equal(data.platform, targets.get(host));
  assert.deepEqual(data.measurement, summarize(sample()));
  assert.equal(data.worker, true);
  const keys = host === 'browser' ? ['js'] : ['addon', 'js'];
  assert.deepEqual(Object.keys(data.benchmark ?? {}).sort(), keys);
  for (const key of keys) {
    const samples = data.benchmark[key];
    assert.ok(Array.isArray(samples));
    assert.equal(samples.length, trials);
    for (const ms of samples) assert.ok(Number.isFinite(ms) && ms > 0, 'Invalid elapsed time');
  }
  if (host === 'browser') return;
  assert.equal(data.node, expectedVersion);
  // All recorded native targets are arm64. The reader may run on another architecture.
  assert.equal(data.arch, 'arm64');
  assert.equal(data.napi, true);
  assert.equal(data.wasm, host !== 'ios-simulator');
}

test('a report from the wrong host or an incomplete native check fails', () => {
  const valid = { platform: 'android', arch: 'arm64', node: expectedVersion, worker: true,
    napi: true, wasm: true, benchmark: { js: Array(trials).fill(5), addon: Array(trials).fill(1) }, measurement: summarize(sample()) };
  check(valid, 'android');
  check({ ...valid, platform: 'darwin' }, 'mac');
  assert.throws(() => check({ ...valid, platform: 'darwin', arch: 'x64' }, 'mac'), assert.AssertionError);
  assert.throws(() => check(valid, 'mac'), assert.AssertionError);
  assert.throws(() => check(valid, 'ios-simulator'), assert.AssertionError);
  assert.throws(() => check(valid, 'browser'), assert.AssertionError);
  for (const key of Object.keys(valid)) {
    assert.throws(() => check({ ...valid, [key]: undefined }, 'android'), assert.AssertionError);
  }
});

test('synthetic values alone cannot pass as a timed run', () => {
  const valid = { platform: 'browser', worker: true, measurement: summarize(sample()) };
  assert.throws(() => check(valid, 'browser'), assert.AssertionError);
  const values = Array(trials).fill(5);
  for (const js of [[], values.slice(1), values.with(0, 0), values.with(0, NaN), values.with(0, Infinity)]) {
    assert.throws(() => check({ ...valid, benchmark: { js } }, 'browser'), assert.AssertionError);
  }
  check({ ...valid, benchmark: { js: values } }, 'browser');
});

for (const path of process.argv.slice(2)) {
  const host = basename(dirname(path));
  test('portable sample in ' + host + '/' + basename(path), () => {
    check(JSON.parse(readFileSync(path)), host);
  });
}
