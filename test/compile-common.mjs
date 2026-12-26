/** Where the compiled example is, and one run of each way of executing it. */
import { execFileSync } from 'node:child_process';
import { join, resolve } from 'node:path';

export const root = resolve(import.meta.dirname, '..');
export const out = join(root, 'out/compile');
export const score = join(out, 'js/score.f32');
/** The JavaScript is stripped beforehand for both Node runs, so they execute the same files. */
export const ways = {
  'node-jit': [process.execPath, join(out, 'js/play.mjs')],
  'node-jitless': [process.execPath, '--jitless', join(out, 'js/play.mjs')],
  compiled: [join(out, 'mac/host')],
};
export function run([program, ...words], samples = '-') {
  return JSON.parse(execFileSync(program, [...words, score, samples], { encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'] }));
}
