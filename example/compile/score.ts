/** The fixed input of every comparison: for each event its block, its number of notes and their numbers (synth.ts STRIDE). */
import { BLOCK, STRIDE, VOICES } from './synth.ts';

export function makeScore(seconds: number, rate: number): Float32Array {
  const blocks = Math.floor((seconds * rate) / BLOCK);
  const out: number[] = [blocks];
  let x = 20261226;
  const next = (): number => {
    x = (Math.imul(x, 1664525) + 1013904223) >>> 0;
    return x / 4294967296;
  };
  let voice = 0;
  for (let b = 0; b < blocks; b += 40) {
    out.push(b, 2);
    for (let n = 0; n < 2; n++) {
      out.push(voice, 55 * (1 + Math.floor(next() * 24)), 0.4 + 1.6 * next(), next(), n === 0 ? 0 : 0.6 * next(), 2 * next() - 1);
      voice = (voice + 1) % VOICES;
    }
  }
  if (out.some((v, i) => i > 0 && !Number.isFinite(v)) || STRIDE !== 6) throw new Error('The score is not made of numbers');
  return new Float32Array(out);
}
