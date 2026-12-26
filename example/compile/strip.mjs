/** Writes the TypeScript modules as JavaScript: `node --jitless` cannot strip types itself, because Node.js does that with WebAssembly. strip.mjs <folder> */
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { stripTypeScriptTypes } from 'node:module';
import { join } from 'node:path';

const to = process.argv[2];
if (!to) throw new Error('strip.mjs <folder>');
mkdirSync(to, { recursive: true });
for (const name of ['synth', 'score', 'play', 'math']) {
  const text = stripTypeScriptTypes(readFileSync(join(import.meta.dirname, `${name}.ts`), 'utf8'));
  writeFileSync(join(to, `${name}.mjs`), text.replaceAll(/(from '\.\/\w+)\.ts'/g, "$1.mjs'"));
}
const { makeScore } = await import(join(to, 'score.mjs'));
writeFileSync(join(to, 'score.f32'), new Uint8Array(makeScore(20, 48000).buffer));
