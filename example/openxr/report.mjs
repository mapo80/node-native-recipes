// Reads what a run wrote and prints a table: node report.mjs frames.csv [shown.csv] [--join]
// --join puts the steps with the same mode and load together.
// shown.csv comes only from the stand-in runtime: which picture stood at each beat of the screen.
import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';

export const read = file => {
  const [names, ...lines] = readFileSync(file, 'utf8').split('\n').filter(l => l && !l.startsWith('#'));
  const keys = names.split(',');
  return lines.map(l => Object.fromEntries(l.split(',').map((x, i) => [keys[i], x === '' ? NaN : Number(x)])));
};
/** The nearest rank, as in ../shared/measure.mjs */
export const rank = (values, p) => {
  const sorted = values.filter(Number.isFinite).sort((a, b) => a - b);
  return sorted.length ? sorted[Math.max(0, Math.ceil(sorted.length * p) - 1)] : NaN;
};

const MODES = ['lockstep', 'ahead', 'ahead, early pose'];
const WARM = 1; // The first second of each step is left out
export function summarize(frames, shown = [], join = false) {
  const groups = new Map();
  for (const step of new Set(frames.map(f => f.step))) {
    const all = frames.filter(f => f.step === step), from = all[0].woke + WARM, last = all.at(-1).woke, kept = all.filter(f => f.woke >= from);
    const period = rank(kept.map(f => f.period), 0.5), pairs = kept.slice(1).map((f, i) => [kept[i], f]), beats = shown.filter(b => b.beat >= from && b.beat <= last);
    const { mode, load } = all[0], key = join ? `${mode} ${load}` : step;
    const g = groups.get(key) ?? { mode: MODES[mode], load, kept: [], wakes: [], skipped: 0, beats: 0, fresh: 0, late: 0, unseen: 0 };
    groups.set(key, g);
    g.kept.push(...kept);
    g.wakes.push(...pairs.map(([p, f]) => (f.woke - p.woke) * 1000));
    // The display had room for so many more: the promised times jump
    g.skipped += pairs.reduce((n, [p, f]) => n + Math.max(0, Math.round((f.display_time - p.display_time) / period) - 1), 0);
    g.beats += beats.length;
    g.fresh += beats.filter(b => b.fresh === 1).length;
    // The window was covered or gone: then nothing of the step counts
    g.unseen += beats.filter(b => !Number.isFinite(b.seen)).length;
    g.late += beats.filter(b => b.fresh === 1 && b.seen - b.meant > period / 2).length;
  }
  return [...groups.values()].map(({ kept, wakes, ...g }) => {
    const of = pick => [0.5, 0.95, 0.99].map(p => rank(kept.map(pick), p));
    return {
      ...g, frames: kept.length, held: kept.filter(f => f.fresh === 0).length, interval: [0.5, 0.95, 0.99].map(p => rank(wakes, p)),
      js: of(f => f.js_ms), waited: of(f => f.waited_ms), cpu: of(f => f.cpu_ms), gpu: of(f => f.gpu_ms),
      age: of(f => (f.submitted - f.located) * 1000), ahead: of(f => (f.display_time - f.located) * 1000), moved: of(f => f.moved_deg), wrong: of(f => f.wrong_deg), wrongMm: of(f => f.wrong_mm),
    };
  });
}

if (import.meta.url === pathToFileURL(process.argv[1]).href) {
  const join = process.argv.includes('--join'), [frames, shown] = process.argv.slice(2).filter(a => a !== '--join');
  const rows = summarize(read(frames), shown ? read(shown) : [], join);
  const three = (x, digits) => x.map(v => (Number.isFinite(v) ? v.toFixed(digits) : '-')).join(' / ');
  const columns = [['mode', r => r.mode], ['JS load', r => r.load], ['frames', r => r.frames], ['skipped', r => r.skipped], ['held', r => r.held], ['new at a beat', r => (r.beats ? `${r.fresh} of ${r.beats}` : '-')], ['seen late', r => (r.beats ? r.late : '-')],
    ['never on the screen', r => (r.beats ? r.unseen : '-')], ['interval ms', r => three(r.interval, 1)], ['JS ms', r => three(r.js, 2)], ['wait for JS ms', r => three(r.waited, 2)], ['XR thread CPU ms', r => three(r.cpu, 2)], ['GPU ms', r => three(r.gpu, 2)],
    ['pose age ms', r => three(r.age, 1)], ['pose to light ms', r => three(r.ahead, 1)], ['late correction deg', r => three(r.moved, 2)], ['pose wrong deg', r => three(r.wrong, 3)], ['pose wrong mm', r => three(r.wrongMm, 2)]];
  console.log(readFileSync(frames, 'utf8').split('\n')[0]);
  console.log('Three numbers: p50 / p95 / p99\n');
  console.log(`| ${columns.map(c => c[0]).join(' | ')} |\n|${columns.map(() => '---').join('|')}|`);
  for (const r of rows) console.log(`| ${columns.map(c => c[1](r)).join(' | ')} |`);
}
