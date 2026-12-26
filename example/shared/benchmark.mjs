/** Repeat the same operation across hosts. Keep timing data out of the fixed fixture. */
export const length = 131072, passes = 32, warmup = 4, trials = 32;

export function count(values) {
  let total = 0;
  for (let i = 0; i < values.length; i++) if (values[i] > 20) total++;
  return total;
}

export function benchmark(addon) {
  const values = new Uint16Array(length + 1).subarray(1);
  for (let i = 0; i < length; i++) values[i] = i % 64;
  const js = [], native = [];
  function batch(fn, samples, round) {
    // Change the threshold case once per scan. Check each answer, even during warmup.
    const expected = length / 64 * 43;
    const start = performance.now();
    for (let i = 0; i < passes; i++) {
      values[0] = 20 + (i & 1);
      if (fn(values) !== expected + (i & 1)) throw new Error('Counter mismatch');
    }
    const elapsed = performance.now() - start;
    if (round >= warmup) samples.push(elapsed);
  }
  for (let i = 0; i < warmup + trials; i++) {
    if (addon && i % 2 === 1) batch(addon, native, i);
    batch(count, js, i);
    if (addon && i % 2 === 0) batch(addon, native, i);
  }
  return addon ? { js, addon: native } : { js };
}
