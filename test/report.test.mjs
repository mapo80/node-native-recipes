import { test } from 'node:test';
import assert from 'node:assert/strict';
import { stats, compare } from './stats.mjs';

test('measured times use the middle pair for even samples and nearest rank for p95', () => {
  const values = Array.from({ length: 32 }, (_, i) => 32 - i);
  assert.deepEqual(stats(values), { p50: 16.5, p95: 31, max: 32 });
  assert.equal(values[0], 32);
  assert.deepEqual(stats([9, 1, 2]), { p50: 2, p95: 9, max: 9 });
  assert.throws(() => stats([]));
  for (const n of [0, NaN, -2, Infinity, undefined]) assert.throws(() => stats([n]));
});

test('compute a ratio per pair, then its median and the strict win count', () => {
  assert.deepEqual(compare([2, 20, 4], [2, 5, 1]), { ratio: 4, wins: 2 });
  assert.deepEqual(compare([3, 5], [6, 10]), { ratio: 0.5, wins: 0 });
  assert.throws(() => compare([3, 4], [2]));
  assert.throws(() => compare([3], [0]));
});
