/** The synthesizer in Node.js on a score: play.ts <score> <file for the samples, or -> . Prints what host.c prints. */
import { readFileSync, writeFileSync } from 'node:fs';
import { BLOCK, STRIDE, Synth } from './synth.ts';

const bytes = readFileSync(process.argv[2] as string);
const score = new Float32Array(bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.byteLength) as ArrayBuffer);
const to = process.argv[3] ?? '-';
const blocks = score[0] as number;

function play(keep: Float32Array | null): void {
  const synth = new Synth(48000, 7);
  const left = new Float32Array(BLOCK), right = new Float32Array(BLOCK);
  let at = 1;
  for (let b = 0; b < blocks; b++) {
    while (at < score.length && (score[at] as number) <= b) {
      const count = score[at + 1] as number;
      synth.command(score.subarray(at + 2, at + 2 + count * STRIDE), count);
      at += 2 + count * STRIDE;
    }
    synth.render(left, right);
    if (keep) {
      keep.set(left, 2 * b * BLOCK);
      keep.set(right, (2 * b + 1) * BLOCK);
    }
  }
}

// The first pass warms the JIT, where there is one. The second is timed. A third keeps the samples.
play(null);
const from = process.cpuUsage();
play(null);
const used = process.cpuUsage(from);
console.log(JSON.stringify({ blocks, cpuMsPerSecond: (used.user + used.system) / 1000 / ((blocks * BLOCK) / 48000) }));
if (to !== '-') {
  const keep = new Float32Array(2 * BLOCK * blocks);
  play(keep);
  writeFileSync(to, new Uint8Array(keep.buffer));
}
