import { test } from 'node:test';
import assert from 'node:assert/strict';
import { Worker } from 'node:worker_threads';
import { once } from 'node:events';

test('a live worker reports elapsed times separately from the fixed distribution', async () => {
  const thread = new Worker(new URL('../example/shared/worker.mjs', import.meta.url));
  const [data] = await once(thread, 'message');
  assert.equal(data.measurement.frames, 600);
  assert.equal(data.measurement.p99, 53);
  assert.equal(data.benchmark?.js?.length, 32, 'No measured batch times in the worker response');
  assert.equal(data.benchmark.addon, undefined);
  for (const t of data.benchmark.js) assert.ok(Number.isFinite(t) && t > 0);
});

import { benchmark, count, length, passes, warmup, trials } from '../example/shared/benchmark.mjs';
test('each call observes an offset view and alternates the boundary case', () => {
  let calls = 0;
  const result = benchmark(input => {
    assert.equal(input.length, length);
    assert.equal(input.byteOffset, 2);
    assert.equal(input[0], 20 + (calls++ & 1));
    return count(input);
  });
  assert.equal(calls, passes * (trials + warmup));
  assert.equal(result.addon.length, trials);
  assert.throws(() => benchmark(() => 0), /Counter mismatch/);
});
