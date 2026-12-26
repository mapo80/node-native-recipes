import { sample, summarize } from './measure.mjs';
import { benchmark } from './benchmark.mjs';

const measurement = summarize(sample());
if (typeof process === 'object' && process.versions?.node) {
  const { parentPort, isMainThread, workerData } = await import('node:worker_threads');
  const module = { exports: {} };
  if (workerData) process.dlopen(module, workerData);
  parentPort.postMessage({ measurement, worker: !isMainThread, benchmark: benchmark(module.exports.count) });
} else {
  globalThis.postMessage({ measurement, worker: true, benchmark: benchmark() });
}
