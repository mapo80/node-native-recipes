// The example accepts the path of a bundled extension and a writable path from its host.
import { writeFileSync } from 'node:fs';
import { Worker } from 'node:worker_threads';
import { sample } from './measure.mjs';
import assert from 'node:assert/strict';

const [, , library, result] = process.argv;
const module = { exports: {} };
process.dlopen(module, library);
const values = sample();
assert.equal(module.exports.count(Uint16Array.of(99, 20, 21, 0).subarray(1, 3)), 1);
assert.equal(module.exports.count(new Uint16Array()), 0);
assert.throws(() => module.exports.count(new Uint8Array(2)), TypeError);
const { measurement, worker, benchmark } = await new Promise((resolve, reject) => {
  const thread = new Worker(new URL('./worker.mjs', import.meta.url), { workerData: library });
  thread.once('message', resolve);
  thread.once('error', reject);
  thread.once('exit', code => reject(new Error('Worker exited before replying. Exit code ' + code)));
});
assert.equal(module.exports.count(values), measurement.over20);
const wasm = typeof WebAssembly === 'object' && WebAssembly.validate(Uint8Array.of(0, 97, 115, 109, 1, 0, 0, 0));
const row = { platform: process.platform, arch: process.arch, node: process.version, wasm, napi: true, worker, measurement, benchmark };
writeFileSync(result, JSON.stringify(row) + '\n');
console.log(JSON.stringify(row));
