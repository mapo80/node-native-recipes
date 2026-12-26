import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

const read = file => readFileSync(new URL('../' + file, import.meta.url), 'utf8');
const [header, ...lines] = read('evidence/case-study/application-library.csv').trim().split('\n');
const names = header.split(',');
const rows = lines.map(line => Object.fromEntries(line.split(',').map((cell, i) => [names[i], cell])));
const values = (target, arm, name) => rows.filter(r => r.target === target && r.arm === arm && r[name] !== '').map(r => Number(r[name]));
const median = list => { const s = [...list].sort((a, b) => a - b), m = s.length >> 1; return s.length % 2 ? s[m] : (s[m - 1] + s[m]) / 2; };
const mean = list => list.reduce((a, b) => a + b, 0) / list.length;
const has = cells => assert.ok(read('RESULTS.md').split('\n').includes('| ' + cells.join(' | ') + ' |'), cells.join(' | '));
const whole = v => Math.round(v).toLocaleString('en-US');

test('the application table follows from the recorded launches', () => {
  const pair = (target, name) => ['before', 'after'].map(arm => values(target, arm, name));
  const start = pair('desktop', 'start_to_scene_ms'), rss = pair('desktop', 'peak_rss_mb'), p99 = pair('desktop', 'frame_interval_p99_ms');
  assert.deepEqual([...start, ...rss, ...p99].map(v => v.length), [8, 8, 4, 4, 4, 4]);
  has(['Desktop, start to interactive 3D scene, median', ...start.map(v => whole(median(v)) + ' ms'), '8']);
  has(['Desktop, peak resident memory in a whole session, median', ...rss.map(v => whole(median(v)) + ' MB'), '4']);
  has(['Desktop, frame interval p99 in a whole session, median', ...p99.map(v => median(v).toFixed(2) + ' ms'), '4']);
  const phone = pair('android', 'start_to_scene_ms'), layout = pair('android', 'slowest_layout_ms');
  assert.deepEqual([...phone, ...layout].map(v => v.length), [8, 8, 7, 6]);
  has(['Android phone from 2017, start to interactive 3D scene, mean', ...phone.map(v => (mean(v) / 1000).toFixed(1) + ' s'), '8']);
  has(['Android phone from 2017, slowest interface layout per launch, median', ...layout.map(v => whole(median(v)) + ' ms'), '7 and 6']);
});

test('the statements about blocks and ranges hold', () => {
  const only = arm => rows.filter(r => r.session === 'start-only' && r.arm === arm).map(r => Number(r.start_to_scene_ms));
  assert.ok(Math.max(...only('after')) < Math.min(...only('before')));
  const gains = ['start-a', 'start-b'].flatMap(session => [0, 4].map(from => {
    const block = rows.filter(r => r.session === session && Number(r.order) > from && Number(r.order) <= from + 4), of = arm => mean(block.filter(r => r.arm === arm).map(r => Number(r.start_to_scene_ms)));
    return (of('before') - of('after')) / 1000;
  }));
  assert.equal(gains.length, 4);
  assert.deepEqual([Math.min(...gains).toFixed(1), Math.max(...gains).toFixed(1)], ['0.9', '2.9']);
});
