/**
 * Which functions of a compiled library put a number in a box, read from the LLVM text that the compiler leaves beside the archive:
 *   node test/compile-boxes.mjs <library.lib.ll> <function> [<function> …]
 * Follows the calls from each named function and fails when one of them can box. Names are matched by their end, as in Synth_render.
 */
import { readFileSync } from 'node:fs';

const [file, ...names] = process.argv.slice(2);
const calls = new Map();
let name = '';
for (const line of readFileSync(file, 'utf8').split('\n')) {
  const start = /^define [^@]*@"?([\w.$]+)"?\(/.exec(line);
  if (start) calls.set((name = start[1]), new Set());
  else if (name) for (const [, to] of line.matchAll(/(?:call|invoke) [^@]*@"?([\w.$]+)"?\(/g)) calls.get(name).add(to);
  if (line === '}') name = '';
}
let bad = false;
for (const wanted of names) {
  const roots = [...calls.keys()].filter((f) => f.endsWith(wanted));
  if (roots.length === 0) throw new Error(`No function ends in ${wanted}`);
  for (const root of roots) {
    const from = new Map([[root, null]]);
    for (const f of from.keys()) for (const to of calls.get(f) ?? []) if (!from.has(to)) from.set(to, f);
    const way = [];
    for (let at = from.has('scr_union_new_f64') ? 'scr_union_new_f64' : null; at; at = from.get(at)) way.unshift(at);
    console.log(way.length ? `${root} can box: ${way.join(' > ')}` : `${root} never boxes a number`);
    bad ||= way.length > 0;
  }
}
process.exitCode = bad ? 1 : 0;
