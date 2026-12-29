// Compresses Node's own JavaScript, after lighten.mjs, into one zstd frame: 4.4 MB in 0.8 MB. tools/js2c.cc (patch 04) embeds the frame in place of the texts and the
// library opens it when it loads. The strings are Latin-1, so other characters are written as escapes. acorn checks that the code still says the same.
//
//   node runtime/small/pack.mjs <Node.js sources>
import { existsSync, readFileSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { constants, zstdCompressSync, zstdDecompressSync } from 'node:zlib';
import { createRequire } from 'node:module';
import { inside } from './lighten.mjs';

const sources = resolve(process.argv[2]), lines = [], texts = [];
const { parse } = createRequire(import.meta.url)(join(sources, 'deps/acorn/acorn/dist/acorn.js'));
/** What a text says, however its letters are written: null when a tag is given them as they are written. */
function said(file, text) {
  const letters = (s) => s.replace(/\\u([\da-f]{4})/g, (_all, n) => String.fromCharCode(parseInt(n, 16)));
  let tagged = false;
  const tree = JSON.stringify(parse(text, { ecmaVersion: 'latest', sourceType: file.endsWith('.mjs') ? 'module' : 'script', allowReturnOutsideFunction: true, allowAwaitOutsideFunction: true }), (key, v) => {
    if (v?.type === 'TaggedTemplateExpression') tagged ||= v.quasi.quasis.some((q) => /\\u|[^\0-\x7f]/.test(q.value.raw));
    return key === 'start' || key === 'end' || key === 'raw' ? undefined : key === 'pattern' ? letters(v) : key === 'value' && v instanceof RegExp ? undefined : v;
  });
  return tagged ? null : tree;
}
let at = 0;
for (const file of inside(sources)) {
  let text = readFileSync(join(sources, file));
  if (text.length === 0) continue;
  if (text.some((b) => b > 127)) {
    const was = text.toString(), plain = was.replace(/[^\0-\x7f]/g, (c) => `\\u${c.charCodeAt(0).toString(16).padStart(4, '0')}`);
    // Read as code the two say one thing: so every such letter was within a string or an expression.
    if (said(file, was) === null || said(file, plain) !== said(file, was)) { console.log(`${file} stays outside: its letters are not all in strings`); continue; }
    text = Buffer.from(plain);
    writeFileSync(join(sources, file), text);
  }
  lines.push(`${file} ${at} ${text.length}`);
  texts.push(text);
  at += text.length;
}
const all = Buffer.concat(texts), packed = zstdCompressSync(all, { params: { [constants.ZSTD_c_compressionLevel]: 22, [constants.ZSTD_c_windowLog]: 23, [constants.ZSTD_c_contentSizeFlag]: 1 } });
if (!zstdDecompressSync(packed).equals(all)) throw new Error('What was packed does not open as it was');
const put = (name, bytes) => { const to = join(sources, 'tools', name); if (!existsSync(to) || !readFileSync(to).equals(bytes)) writeFileSync(to, bytes); };
put('pack.zst', packed);
put('pack.txt', Buffer.from(`${all.length}\n${lines.join('\n')}\n`));
console.log(`Node's own JavaScript in one piece: ${lines.length} files, ${(all.length / 1e6).toFixed(2)} MB in ${(packed.length / 1e6).toFixed(2)}`);
