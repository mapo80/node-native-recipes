# Node.js native build recipes

**Run one JavaScript worker in a desktop process, a browser tab and two native mobile apps.** Build a small Node.js 26.15.1 runtime for each native host. Measure when a typed-array loop is worth moving into a C add-on. Inspect the raw observations before choosing an architecture.

[Performance report](RESULTS.md) · [Desktop](docs/desktop.md) · [Browser](docs/browser.md) · [Mobile](docs/mobile.md) · [Build internals](docs/node.md) · [Sources and credits](NOTICE.md)

This is an independent set of build recipes and a runnable reference application. It is for teams that want to keep their existing JavaScript computation and control native packaging, startup and hardware access. You can try the shared code with just Node.js. The native examples require a compiler. No prebuilt runtimes, phone credentials or application assets are included.

```mermaid
flowchart TB
    A["Shared ES modules · fixture, timing and checks"] --> B["Browser module worker"]
    A --> C["Node.js worker_threads"]
    B --> D["Chromium · Firefox · WebKit"]
    C --> E["macOS · node executable"]
    C --> F["Android · libnode.so"]
    C --> G["iOS · NodeMobile.framework"]
    E --> H["Same C counter · Node-API 8"]
    F --> H
    G --> H
```

**What is shared?** The worker and its computation. Browsers use their own JavaScript engine. The native hosts run Node.js. The C extension has one source file and a different binary for each ABI. Each mobile UI stays on the platform's main thread.

## Start in a minute

Use [Node.js 26.15.1](https://nodejs.org/download/release/v26.15.1/) on your development machine. From the repository root, run these checks. They use built-in Node modules only.

```sh
git clone https://github.com/mapo80/node-native-recipes.git
cd node-native-recipes
node test/check.mjs
node test/timing.mjs
node test/report.mjs
```

The first command after changing directory checks the fixture and rejects incomplete reports. The next measures the local JavaScript loop in a real worker. The last reads the saved results. For an interactive demo, [serve the four browser files](docs/browser.md).

## Pick a build

Commands below assume Bash on Apple silicon and the tools listed on each platform page. **Build one target at a time**. Run `./test/cache.sh` and `./test/patches.sh` before a long compile. The latter downloads and verifies the Node.js archive. A full compilation can take tens of minutes and many gigabytes.

| Target | Build the runtime | Build and exercise the sample | Evidence |
|---|---|---|---|
| [Desktop · macOS arm64](docs/desktop.md) | `./build.sh mac` | `./example/mac.sh` | Native process |
| [Browser](docs/browser.md) | Serve `example/shared` | `node test/browser.mjs` after Playwright setup | Three headless engines |
| [Android arm64-v8a](docs/mobile.md#android) | `./build.sh android` | `./example/android.sh && ./test/android-emulator.sh` | Debug APK on API 35 emulator |
| [iOS Simulator arm64](docs/mobile.md#ios) | `./build.sh ios-simulator` | `./example/ios.sh ios-simulator && ./test/ios-simulator.sh` | iPhone 17 Simulator |
| [iOS device arm64](docs/mobile.md#ios) | `./build.sh ios` | `./example/ios.sh ios` | Link and binary layout only |

The sample was compiled against existing builds of the pinned runtime. The [test record](RESULTS.md) distinguishes these live runs, patch checks, fixture replays and pending clean builds. Windows, Linux desktop and physical phones have no measured results here.

## What we measured

The same worker counts values over 20 in a typed array. Each batch visits 4,194,304 elements. The mobile environments ran on the same M2 Pro Mac as the desktop process. Each cell below is the median of 32 batches from a single run.

| Host | JS run 1 (ms) | JS run 2 (ms) | C run 1 (ms) | C run 2 (ms) |
|---|---:|---:|---:|---:|
| macOS | 3.294 | 3.297 | 0.614 | 0.614 |
| Android emulator | 3.531 | 16.437 | 0.625 | 0.617 |
| iOS Simulator, JIT-less V8 | 166.248 | 177.226 | 0.645 | 0.622 |
| Chromium | 3.300 | 3.950 | — | — |
| Firefox | 3.000 | 3.000 | — | — |
| WebKit | 2.500 | 3.000 | — | — |

Both runs favored C for this loop on all three native hosts. Android JS varied substantially between sessions. The iOS Simulator ran while the Mac was busy with simulator startup. The browser has no native add-on here. These numbers exclude app startup, rendering and I/O.

**[See distributions, raw samples and charts](docs/performance.md)** · [Why the build choices matter](docs/node.md) · [Image and startup measurements](docs/case-study.md) · [Metal build recipe](docs/metal.md)

### How the same approach worked in a renderer

The separate [application case study](docs/case-study.md) follows image decoding, Node-API drawing loops, texture preparation and Metal compilation. In [six alternating installations](docs/case-study.md#with-the-integrated-outline-change) on one booted iOS Simulator, median time through the menus to a live session fell from **17.030 to 5.882 seconds**. Both versions used the same Node.js runtime. These are measurements of one application on the Mac. The [full sessions on newly created simulators](docs/case-study.md#full-application-runs) and [a visually incorrect build](docs/case-study.md#why-a-fast-run-was-rejected) show why a single timing can mislead.

## What to take into another project

1. Start with [the worker](example/shared/worker.mjs) and replace [the calculation](example/shared/measure.mjs) with a deterministic operation from your app. Keep filesystem and UI dependencies at the host boundary.
2. Run the same fixtures in a browser and in Node. Confirm offsets, empty input, errors and numeric precision. A matching screenshot alone cannot establish numeric parity.
3. Time the costly loop with [the paired benchmark](example/shared/benchmark.mjs). Only move work into [the add-on](example/count.c) if the effect survives real inputs and call overhead.
4. Choose the [Node features and patches](docs/node.md) your application needs. Compile each native dependency for the selected target. Keep the JavaScript source, toolchain inputs and dependency notices together.
5. Own startup, interruption, cancellation and recovery in your host. This example completes one finite job per process. Long-running engines need a lifecycle design and tests on real hardware.

## Limits that change a design

* **iOS** uses a reduced, JIT-less V8 build. The native WebAssembly probe fails by design. Audit packages that select a WebAssembly backend at import time.
* **Android and macOS** passed the small WebAssembly validation probe. This alone gives no compatibility guarantee for a particular engine, npm module or native binary.
* **Browser** code has no Node runtime or native add-on. Keep the shared module graph free of unconditional `node:` imports.
* **Distribution** requires your own signing, policy review and dependency inventory. Read [the provenance notes](NOTICE.md) before shipping a derivative.

## License

Original code and documentation are available under the [Apache License 2.0](LICENSE). Third-party components retain their own licenses. See [NOTICE.md](NOTICE.md) for per-patch attribution and distribution considerations.
