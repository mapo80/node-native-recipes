# Browser · a module worker

[Overview](../README.md) · [Results](../RESULTS.md) · [Desktop](desktop.md) · [Mobile](mobile.md) · [Node.js internals](node.md)

For a browser target, ship a web application. The same worker source runs under the browser's own engine. Node.js is useful on the development machine to test the code and drive Playwright. No Node binary, Node-API add-on, local server inside the page or WebAssembly runtime is required by the example.

## Build a static site

The modules use browser-compatible JavaScript directly. From the repository root, copy exactly these four files. The Node entry point stays out of the web distribution.

```sh
mkdir -p .build/web
cp example/shared/index.html example/shared/worker.mjs \
   example/shared/measure.mjs example/shared/benchmark.mjs .build/web/
python3 -m http.server 8765 --bind 127.0.0.1 --directory .build/web
```

Open [the local page](http://127.0.0.1:8765/). Stop the server with Ctrl+C. Expect the label **Worker complete**, a fixed 600-value distribution and a separate measured median. Your median will vary.

```mermaid
flowchart LR
    A["index.html"] -->|"type = module"| B["worker.mjs"]
    B --> C["measure.mjs · correctness"]
    B --> D["benchmark.mjs · elapsed time"]
    C --> E["postMessage"]
    D --> E
    E --> F["Render results in the page"]
```

## Run the three-engine test

Use the pinned development Node version and npm in a disposable checkout. Browser downloads may be large.

```sh
npm install --no-save --package-lock=false playwright@1.66.0
./node_modules/.bin/playwright install chromium firefox webkit
node test/browser.mjs
node test/check.mjs .build/browser/*.json
```

[The check](../test/browser.mjs) binds to a random loopback port, serves only the four files, starts one browser at a time, reads the worker's actual message and verifies the result. JSON goes to `.build/browser/`. Playwright WebKit here is a desktop test engine. Run Safari on a real iPhone before drawing conclusions about iOS Safari performance.

## Porting rules

* Use portable ES modules, typed arrays and a small adapter for messages. The worker imports `node:worker_threads` dynamically only in a Node environment. A bundler that resolves every dynamic import may need a separate web entry. Avoid injecting a fake `process.versions.node`.
* Serve modules over HTTP or HTTPS with a JavaScript MIME type. Keep the worker URL on the same origin. Check `worker-src` if a content security policy blocks worker creation.
* Profile transfers and serialization with production data. This benchmark constructs its array in the worker and returns only numbers. It excludes payload transfer, rendering and startup. Browser timers can have coarse precision.
* For native-only dependencies choose a browser implementation or a web-specific feature boundary. This example keeps the JavaScript implementation available everywhere.

See [Web Workers](https://developer.mozilla.org/en-US/docs/Web/API/Web_Workers_API/Using_web_workers), [performance.now](https://developer.mozilla.org/en-US/docs/Web/API/Performance/now) and [Playwright browser installation](https://playwright.dev/docs/browsers).
