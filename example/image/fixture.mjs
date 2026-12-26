/** Deterministic inputs shared by the tests and the benchmark. */

/** A small linear congruential generator. The same seed gives the same sequence in every engine. */
export function numbers(seed) {
  let state = seed >>> 0;
  return () => (state = (Math.imul(state, 1664525) + 1013904223) >>> 0) / 2 ** 32;
}

/** Smooth gradients with a varying alpha channel and some noise. */
export function picture(width, height) {
  const next = numbers(width * 31 + height), pixels = new Uint8Array(width * height * 4);
  for (let y = 0, i = 0; y < height; y++) {
    for (let x = 0; x < width; x++, i += 4) {
      const noise = next() * 32;
      pixels[i] = x * 223 / width + noise;
      pixels[i + 1] = y * 223 / height + noise;
      pixels[i + 2] = (x ^ y) & 255;
      pixels[i + 3] = (x >> 4) + (y >> 4) & 1 ? 255 : (x * 3 + y) & 255;
    }
  }
  return pixels;
}

/** A closed star with `corners` points. Only basic arithmetic is used, so the input is the same on every platform. */
export function star(corners, width, height) {
  const points = new Float64Array(corners * 2);
  for (let i = 0; i < corners; i++) {
    // Walk around a square and pull every second corner towards the centre.
    const t = i * 4 / corners, edge = Math.floor(t), along = (t - edge) * 2 - 1;
    const reach = i % 2 ? 0.7 : 0.98;
    const x = [along, 1, -along, -1][edge], y = [-1, along, 1, -along][edge];
    points[i * 2] = width / 2 * (1 + x * reach);
    points[i * 2 + 1] = height / 2 * (1 + y * reach);
  }
  return points;
}
