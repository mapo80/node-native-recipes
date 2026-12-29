// Removes comments and white space from the JavaScript that Node.js carries inside itself: 7.7 MB in the sources as released.
// Names, order and statements stay. Uses the minifier of rolldown, pinned in package.json.
//
//   node runtime/small/lighten.mjs <Node.js sources>
import { readdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

// What node.gyp and configure.py put in besides lib/.
const TOOLS = ['splaytree', 'codemap', 'consarray', 'csvparser', 'profile', 'profile_view', 'logreader', 'arguments', 'tickprocessor', 'sourcemap', 'tickprocessor-driver'];
/** The files that go into the library, by their place in the sources. */
export const inside = (sources) => [...readdirSync(join(sources, 'lib'), { recursive: true }).filter((f) => /\.m?js$/.test(f)).sort().map((f) => `lib/${f}`), ...TOOLS.map((t) => `deps/v8/tools/${t}.mjs`),
  'deps/acorn/acorn/dist/acorn.js', 'deps/acorn/acorn-walk/dist/walk.js', 'deps/minimatch/index.js', 'deps/undici/undici.js'];

/** A text of Node's without comments and spaces. */
export async function lightened() {
  const { minifySync } = await import('rolldown/utils');
  return (file, was) => {
    // Node wraps each in a function of its own, so a `return` outside any function is right there: read as CommonJS, which allows it.
    const { code, errors } = minifySync(file.endsWith('.mjs') ? file : file.replace(/\.js$/, '.cjs'), was, { compress: false, mangle: false, codegen: { removeWhitespace: true } });
    if (errors.length > 0 || (code === '' && was.trim() !== '')) throw new Error(`${file}: ${errors.map((e) => e.message).join('; ') || 'nothing left of it'}`);
    return code;
  };
}

async function lighten(sources) {
  const light = await lightened(), files = inside(sources);
  let before = 0, after = 0;
  for (const file of files) {
    const at = join(sources, file), was = readFileSync(at, 'utf8'), code = light(file, was);
    writeFileSync(at, code);
    before += was.length;
    after += code.length;
  }
  console.log(`Node's own JavaScript: ${files.length} files, ${(before / 1e6).toFixed(2)} MB, now ${(after / 1e6).toFixed(2)}`);
}
if (import.meta.main) await lighten(process.argv[2]);
