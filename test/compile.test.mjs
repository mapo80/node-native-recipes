/** After ./example/compile/build.sh mac: the compiled synthesizer gives the samples of Node.js, with and without a JIT, and they are no silence. */
import assert from 'node:assert/strict';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { out, run, ways } from './compile-common.mjs';

const folder = mkdtempSync(join(tmpdir(), 'compile-'));
test.after(() => rmSync(folder, { recursive: true }));
const samples = {};
for (const [name, way] of Object.entries(ways)) {
  const file = join(folder, name);
  const report = run(way, file);
  assert.equal(report.blocks, 7500);
  samples[name] = readFileSync(file);
}

test('the reference is 20 s of sound', () => {
  const bytes = samples['node-jit'];
  const values = new Float32Array(bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.length));
  assert.equal(values.length, 2 * 128 * 7500);
  assert.ok(values.every(Number.isFinite));
  assert.ok(values.filter((x) => Math.abs(x) > 0.001).length > values.length / 2);
});
test('without a JIT the samples are the same bytes', () => assert.ok(samples['node-jitless'].equals(samples['node-jit'])));
test('compiled ahead of time the samples are the same bytes', () => assert.ok(samples.compiled.equals(samples['node-jit'])));
test('every statement of the library compiles', () => assert.match(readFileSync(join(out, 'mac/coverage.txt'), 'utf8'), /\(100%\)/));
