// node test/pe-imports.mjs <file>. Check how a Windows x64 add-on finds Node-API. Runs on any system.
// GNU ld leaves the terminating entry out of the delay directory size, and some readers then print nothing.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

const data = readFileSync(process.argv[2]);
const header = data.readUInt32LE(0x3c), optional = header + 24;
assert.equal(data.toString('latin1', header, header + 4), 'PE\0\0');
assert.equal(data.readUInt16LE(header + 4), 0x8664, 'Expected x64');
assert.equal(data.readUInt16LE(optional), 0x20b, 'Expected PE32+');
const first = optional + data.readUInt16LE(header + 20);
const sections = Array.from({ length: data.readUInt16LE(header + 6) }, (_, i) => {
  const at = first + i * 40;
  return { size: Math.max(data.readUInt32LE(at + 8), data.readUInt32LE(at + 16)), address: data.readUInt32LE(at + 12), file: data.readUInt32LE(at + 20) };
});
const place = address => {
  const section = sections.find(s => address >= s.address && address < s.address + s.size);
  assert.ok(section, 'Address outside every section');
  return address - section.address + section.file;
};
const text = address => { const at = place(address); return data.toString('latin1', at, data.indexOf(0, at)); };
const directory = index => data.readUInt32LE(optional + 112 + index * 8);
function names(table) {
  const list = [];
  for (let at = place(table); data.readBigUInt64LE(at) !== 0n; at += 8) {
    const entry = data.readBigUInt64LE(at);
    if (entry < 2n ** 63n) list.push(text(Number(entry) + 2));
  }
  return list;
}
// Walk until the empty descriptor. Field positions follow IMAGE_IMPORT_DESCRIPTOR and IMAGE_DELAYLOAD_DESCRIPTOR.
function modules(index, width, nameField, tableField) {
  const found = new Map();
  if (directory(index) === 0) return found;
  for (let at = place(directory(index)); data.readUInt32LE(at + nameField) !== 0; at += width) {
    found.set(text(data.readUInt32LE(at + nameField)).toLowerCase(), names(data.readUInt32LE(at + tableField)));
  }
  return found;
}
const imports = modules(1, 20, 12, 0), delayed = modules(13, 32, 4, 16);
const exported = directory(0), exports = [];
if (exported) {
  const at = place(exported), table = place(data.readUInt32LE(at + 32));
  for (let i = 0; i < data.readUInt32LE(at + 24); i++) exports.push(text(data.readUInt32LE(table + i * 4)));
}
assert.ok(exports.includes('napi_register_module_v1'), 'The registration function is not exported');
assert.deepEqual([...delayed.keys()], ['node.exe'], 'Node-API must be resolved from the host when first used');
assert.ok(delayed.get('node.exe').includes('napi_get_cb_info'));
for (const name of imports.keys()) {
  assert.ok(name === 'kernel32.dll' || name.startsWith('api-ms-win-crt-'), 'Unexpected dependency ' + name);
}
console.log(`x64, ${delayed.get('node.exe').length} delayed Node-API functions`);
