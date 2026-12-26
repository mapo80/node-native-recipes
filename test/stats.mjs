import assert from 'node:assert/strict';

export function stats(values) {
  assert.ok(values.length > 0);
  assert.ok(values.every(ms => Number.isFinite(ms) && ms > 0));
  const sorted = [...values].sort((a,b) => a-b);
  const n = sorted.length, middle = Math.floor(n / 2);
  return {
    p50: n % 2 ? sorted[middle] : (sorted[middle - 1] + sorted[middle]) / 2,
    p95: sorted[Math.ceil(n * 0.95) - 1],
    max: sorted[n - 1]
  };
}

export function compare(js, addon) {
  assert.equal(js.length, addon.length);
  const ratios = js.map((ms, i) => ms / addon[i]);
  return { ratio: stats(ratios).p50, wins: ratios.filter(r => r > 1).length };
}
