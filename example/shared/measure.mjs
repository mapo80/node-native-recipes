/** Synthetic frame intervals in milliseconds. These are fixture values, never a speed test. */
export function sample() {
  return Uint16Array.from({ length: 600 }, (_, i) => i % 71 === 0 ? 53 : i % 17 === 0 ? 26 : 15 + i % 3);
}
export function summarize(values) {
  if (!values.length) throw new RangeError('Need at least one sample');
  const times = values.slice().sort(), frames = times.length;
  const p = q => times[Math.ceil(frames * q) - 1];
  return { frames, p50: p(0.5), p95: p(0.95), p99: p(0.99), over20: times.reduce((n, ms) => n + (ms > 20), 0) };
}
