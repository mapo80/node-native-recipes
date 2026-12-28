import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { read, summarize } from '../example/openxr/report.mjs';
import * as shared from '../example/openxr/app/shared.mjs';
import { CAPACITY, scene } from '../example/openxr/app/scene.mjs';

const at = file => fileURLToPath(new URL('../' + file, import.meta.url));
const page = readFileSync(at('docs/openxr.md'), 'utf8');
const series = n => summarize(read(at(`evidence/openxr/phone-${n}.csv`)), read(at(`evidence/openxr/phone-${n}-shown.csv`)), true);
const plain = s => s.replaceAll('*', '');

test('the table follows from the frames', () => {
  const lines = plain(page).split('\n'), names = { lockstep: 'Lockstep', ahead: 'Ahead', 'ahead, early pose': 'Ahead, early pose' };
  const rows = series(2);
  assert.equal(rows.length, 11);
  for (const r of rows) {
    const cells = [`${r.load} ms`, names[r.mode], `${r.fresh} of ${r.beats}`, r.late, `${r.age[0].toFixed(1)} / ${r.age[1].toFixed(1)} ms`, `${r.ahead[0].toFixed(1)} ms`, `${r.wrong[0].toFixed(2)} / ${r.wrong[1].toFixed(2)}°`];
    assert.ok(lines.includes(`| ${cells.join(' | ')} |`), cells.join(' | '));
  }
});

test('what the page says of the runs holds', () => {
  const of = (rows, mode, load) => rows.find(r => r.mode === mode && r.load === load);
  const first = series(1), second = series(2), third = series(3);
  assert.equal(of(second, 'ahead', 20).held, 245);
  assert.deepEqual([first, second].map(rows => { const r = of(rows, 'lockstep', 8); return r.beats - r.fresh; }), [19, 23]);
  for (const rows of [first, second, third]) for (const r of rows) assert.equal(r.unseen, 0);
  for (const rows of [first, second]) for (const load of [12, 15, 20]) assert.equal(of(rows, 'lockstep', load).late, of(rows, 'lockstep', load).fresh);
  for (const rows of [first, second]) for (const load of [0, 8, 12, 15]) assert.equal(of(rows, 'ahead', load).fresh, of(rows, 'ahead', load).beats);
  assert.equal(of(third, 'lockstep', 12).late, of(third, 'lockstep', 12).fresh);
  assert.equal(of(third, 'ahead', 12).late, 0);
});

test('both threads count the shared memory alike', () => {
  const source = readFileSync(at('example/openxr/app/xr.cpp'), 'utf8');
  const [, names] = source.match(/enum Column \{([^}]*)\}/), columns = names.split(',').map(s => s.trim().toLowerCase());
  assert.deepEqual(columns.slice(0, -1), shared.COLUMNS);
  assert.ok(source.includes(`SLOTS = ${shared.SLOTS},`) && source.includes(`BOX = ${shared.BOX};`) && source.includes(`VIEW = ${shared.VIEW}, HAND = ${shared.HAND},`));
  assert.equal(shared.QUESTION, 3 + 2 * shared.VIEW + 2 * shared.HAND + 2 * shared.HAND_JOINTS);
});

test('the scene fits its memory, with both hands in it', () => {
  const question = new Float32Array(shared.QUESTION), out = new Float32Array(CAPACITY * shared.BOX);
  assert.equal(scene(question, out), CAPACITY - 2);
  question[shared.HANDS_AT] = question[shared.HANDS_AT + shared.HAND] = 1;
  assert.equal(scene(question, out), CAPACITY);
  assert.ok(out.every(Number.isFinite));
});
