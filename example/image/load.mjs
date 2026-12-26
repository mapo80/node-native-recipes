// Load one packaged library by absolute path. A missing or incomplete file stops the host with its path in the message.
import { isAbsolute } from 'node:path';

export function load(library) {
  if (!isAbsolute(library)) throw new TypeError('Expected an absolute library path: ' + library);
  const module = { exports: {} };
  try {
    process.dlopen(module, library);
  } catch (cause) {
    throw new Error('Cannot load the image library: ' + library, { cause });
  }
  for (const name of ['premultiply', 'downscale', 'coverage']) {
    if (typeof module.exports[name] !== 'function') throw new Error(library + ' does not export ' + name);
  }
  return module.exports;
}
