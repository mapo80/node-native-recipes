/** Optional integration check. Install Playwright and its three engines first. */
import { chromium, firefox, webkit } from 'playwright';
import { createServer } from 'node:http';
import { readFile, mkdir, writeFile } from 'node:fs/promises';
import { once } from 'node:events';
import { execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { resolve } from 'node:path';

const root = fileURLToPath(new URL('../', import.meta.url));
const routes = new Map([
  ['/', 'index.html'],
  ['/worker.mjs', 'worker.mjs'],
  ['/benchmark.mjs', 'benchmark.mjs'],
  ['/measure.mjs', 'measure.mjs']
]);
const server = createServer(async (req, res) => {
  const name = routes.get(req.url);
  if (!name) return res.writeHead(404).end();
  try {
    res.setHeader('content-type', name.endsWith('html') ? 'text/html' : 'text/javascript');
    res.end(await readFile(resolve(root, 'example/shared', name)));
  } catch {
    res.writeHead(500).end();
  }
});
server.listen(0, '127.0.0.1');
await once(server, 'listening');
try {
  const folder = resolve(root, '.build/browser');
  await mkdir(folder, { recursive: true });
  for (const engine of [chromium, firefox, webkit]) {
    const file = resolve(folder, engine.name() + '.json');
    const browser = await engine.launch({ headless: true });
    try {
      const page = await browser.newPage();
      await page.goto('http://127.0.0.1:' + server.address().port);
      const el = page.locator('output[data-result]');
      const row = await el.getAttribute('data-result', { timeout: 30000 });
      await writeFile(file, row + '\n');
      console.log(engine.name(), browser.version(), row);
      execFileSync(process.execPath, [resolve(root, 'test/check.mjs'), file], { stdio: 'inherit' });
    } finally {
      await browser.close();
    }
  }
} finally {
  server.close();
}
