// Node.js's side of the OpenXR example. It is asked for a scene, moves the boxes for the moment they will be seen at, and hands them over.
import { writeFileSync } from 'node:fs';
import { BOX, COLUMNS, LOAD_AT, QUESTION, SLOTS } from './shared.mjs';
import { CAPACITY, scene } from './scene.mjs';

const [, , library, output] = process.argv;
const module = { exports: {} };
process.dlopen(module, library);
const xr = module.exports;

// XR_PLAN: mode:extra milliseconds:seconds,... with an optional @hertz at its end
const MODES = ['lockstep', 'ahead', 'ahead-early'];
const [steps, hertz = '72'] = (process.env.XR_PLAN || 'ahead:0:20').split('@');
const plan = Int32Array.from(steps.split(',').flatMap(step => {
  const [mode, load, seconds] = step.split(':');
  return [MODES.indexOf(mode), Number(load), Number(seconds)];
}));
const planned = plan.reduce((sum, x, i) => sum + (i % 3 === 2 ? x : 0), 0);

const questions = new Float32Array(QUESTION * SLOTS), boxes = new Float32Array(CAPACITY * BOX * SLOTS), spent = new Float64Array(SLOTS);
const rows = new Float64Array((planned + 2) * 130 * COLUMNS.length);
const asked = Array.from({ length: SLOTS }, (_, i) => questions.subarray(i * QUESTION, (i + 1) * QUESTION));
const answers = Array.from({ length: SLOTS }, (_, i) => boxes.subarray(i * CAPACITY * BOX, (i + 1) * CAPACITY * BOX));

xr.open(questions, boxes, spent, rows, plan, Number(hertz));
for (let number; (number = xr.next()) !== 0;) {
  const from = performance.now();
  const slot = number % SLOTS;
  const count = scene(asked[slot], answers[slot]);
  // Stands for the rest of a program: so much time, whatever the clock of the processor
  for (const until = from + asked[slot][LOAD_AT]; performance.now() < until;);
  spent[slot] = performance.now() - from;
  xr.give(number, count);
  // The rest of Node.js has its turn between two frames
  await new Promise(setImmediate);
}

const [about, lines] = xr.about();
const text = [`# ${about}`, COLUMNS.join()];
for (let i = 0; i < lines; i++) text.push(Array.from(rows.subarray(i * COLUMNS.length, (i + 1) * COLUMNS.length), x => (Number.isNaN(x) ? '' : +x.toFixed(6))).join());
writeFileSync(output, text.join('\n') + '\n');
