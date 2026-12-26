// node test/image-bench.mjs <library> <output folder> [note about the machine]
// Eight fresh processes in the order A B B A B A A B. A is JavaScript, B is the native library.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { arch, cpus, loadavg, platform, release, totalmem } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import * as reference from '../example/image/reference.mjs';
import { picture, star } from '../example/image/fixture.mjs';
import { load } from '../example/image/load.mjs';
import { order, warmup, recorded, cases, header } from './image-protocol.mjs';

const self = fileURLToPath(import.meta.url);
const [mode, second, third] = process.argv.slice(2);

function run(implementation, library) {
  const image = implementation === 'native' ? load(library) : reference;
  const large = picture(1280, 800), small = picture(4, 4), outline = star(1024, 1200, 700);
  const work = {
    premultiply: { prepare: () => large.slice(), call: pixels => image.premultiply(pixels) },
    downscale: { prepare: () => large, call: pixels => image.downscale(pixels, 1280, 800, 480, 300) },
    coverage: { prepare: () => outline, call: points => image.coverage(points, 1200, 700) },
    'premultiply 4 x 4': { prepare: () => small.slice(), call: pixels => image.premultiply(pixels) }
  };
  const rows = [];
  for (const [name, { calls }] of Object.entries(cases)) {
    const { prepare, call } = work[name];
    for (let iteration = 0; iteration < warmup + recorded; iteration++) {
      const input = prepare();
      let result;
      const cpu = process.cpuUsage(), start = performance.now();
      for (let i = 0; i < calls; i++) result = call(input);
      const wall = performance.now() - start, used = process.cpuUsage(cpu);
      const digest = createHash('sha256').update(result).digest('hex').slice(0, 16);
      rows.push([name, iteration, wall.toFixed(4), ((used.user + used.system) / 1000).toFixed(3), digest]);
    }
  }
  process.stdout.write(JSON.stringify(rows));
}

if (mode === '--run') {
  run(second, third);
} else {
  assert.ok(mode && second, 'Usage: node test/image-bench.mjs <library> <output folder> [note]');
  const library = resolve(mode), folder = resolve(second), lines = [header.join(',')], digests = {};
  const before = loadavg()[0];
  for (const [index, letter] of [...order].entries()) {
    const implementation = letter === 'A' ? 'JavaScript' : 'native';
    const child = spawnSync(process.execPath, [self, '--run', implementation, library], { encoding: 'utf8', maxBuffer: 1 << 24 });
    assert.equal(child.status, 0, child.stderr);
    for (const [name, iteration, wall, cpu, digest] of JSON.parse(child.stdout)) {
      digests[name] ??= digest;
      assert.equal(digest, digests[name], 'Different output for ' + name);
      lines.push([index + 1, implementation, name, iteration, wall, cpu, digest].join(','));
    }
  }
  const environment = {
    date: new Date().toISOString().slice(0, 10), platform: platform(), release: release(), arch: arch(), cpu: cpus()[0].model,
    threads: cpus().length, memoryGiB: Math.round(totalmem() / 2 ** 30), node: process.version,
    build: readFileSync(join(dirname(library), 'build.txt'), 'utf8').trim().split('\n'),
    order, loadBefore: +before.toFixed(2), loadAfter: +loadavg()[0].toFixed(2)
  };
  if (third) environment.note = third;
  mkdirSync(folder, { recursive: true });
  writeFileSync(join(folder, 'samples.csv'), lines.join('\n') + '\n');
  writeFileSync(join(folder, 'environment.json'), JSON.stringify(environment, null, 2) + '\n');
  console.log('Saved', lines.length - 1, 'samples in', folder);
}
