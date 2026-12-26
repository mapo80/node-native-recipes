/** One definition of the image benchmark for the runner, the report and the tests. */
export const order = 'ABBABAAB', warmup = 4, recorded = 8;
export const header = ['process', 'implementation', 'case', 'iteration', 'elapsed_ms', 'cpu_ms', 'digest'];
export const cases = {
  premultiply: { calls: 8, title: 'Premultiply 1280 × 800' },
  downscale: { calls: 4, title: 'Downscale 1280 × 800 to 480 × 300' },
  coverage: { calls: 4, title: 'Coverage 1200 × 700, 1,024 points' },
  'premultiply 4 x 4': { calls: 100000, title: 'Premultiply 4 × 4' }
};
