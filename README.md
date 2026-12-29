# Node.js native build recipes

**Keep application logic in JavaScript and run expensive operations in a native library where measurements justify it.** This project shows how to embed a pinned Node.js runtime on mobile, ship a desktop process, and share a worker with a browser.

[Quick start](#start-in-a-minute) · [Architecture](#architecture) · [Build commands](#pick-a-build) · [Image add-on](docs/image.md) · [Compile TypeScript](docs/compile.md) · [Performance](RESULTS.md) · [Graphics case study](#graphics-application) · [Licenses](NOTICE.md)

| What you can use | What you get |
|---|---|
| [Build recipes](build.sh) | Source verification, target patches, reduced Node.js 26.15.1 builds and cache checks |
| [A smaller Node.js for Android](docs/small-android.md) | `libnode.so` in 32 MB instead of 79, at the same pace on a tablet. Build it or [download it](https://github.com/mapo80/node-native-recipes/releases/tag/node-26.15.1-android-arm64-small) |
| [Runnable example](example/shared/worker.mjs) | A browser page, a macOS process, an Android Activity and an iOS app running the same worker. Native hosts also run a small C extension. |
| [Cross-platform image add-on](docs/image.md) | One C++17 source with a Node-API binding, a JavaScript version with identical output, and builds for macOS, Windows, Linux, Android and iOS |
| [TypeScript compiled ahead of time](docs/compile.md) | One TypeScript synthesizer that runs in Node.js and, as a native library without a JIT, on macOS, in the iOS Simulator and on an Android tablet. Linked for iOS devices |
| [WebAssembly modules as native libraries](docs/wasm.md) | Faster cold starts on two Android devices with the same module, and how to check that its results stay the same |
| [iOS runtime settings](docs/ios-runtime.md) | Two settings that mattered on a physical iPhone: V8's young generation in lite mode and the priority of a busy audio worker |
| [Graphics on phones](docs/phone-graphics.md) | What limited a 3D app on three physical devices: a window setting on iOS, empty interface layers, the choice of graphics backend on Android, and how to compare versions on a warm phone |
| [OpenXR on Android](docs/openxr.md) | An OpenXR session on OpenGL ES whose scene comes from Node.js on another thread, two ways to hand it over with frame times from a phone, and a runtime to try it without a headset. Not run on a headset |
| [Measurements](docs/performance.md) | Raw observations, code to recompute the report and two sessions per environment |
| [Graphics case study](docs/case-study.md) | Architecture and measured results from a separate application. Its renderer, content and image code are not part of this repository. The image add-on here was written separately. |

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

## Architecture

A host starts the job. A worker creates its own input, computes the result and sends back a small message. The browser and native apps load the same worker source. Only the native example calls Node-API.

```mermaid
flowchart TB
    Web["Browser page"] --> BW["Web Worker"]
    Mac["macOS executable"] --> Entry["Node.js main.mjs"]
    Android["Android Activity + JNI"] --> Embed["C++ host runs node::Start once"]
    Apple["iOS UIKit + Objective-C++"] --> Embed
    Embed --> Entry
    Entry --> NW["Node worker_threads"]
    BW --> Job["worker.mjs · measure.mjs · benchmark.mjs"]
    NW --> Job
    Job --> JS["JavaScript counter on all hosts"]
    Job -->|Native benchmark only| C["count.c via Node-API 8"]
    JS --> Msg["Summary and elapsed times"]
    C --> Msg
    Msg -->|Web| Page["Page output"]
    Msg -->|Native| Record["main.mjs writes result.json"]
```

### Desktop

The [macOS launcher](example/mac.sh) starts the pinned Node executable with [main.mjs](example/shared/main.mjs), a bundled `counter.node` path and a writable result path. The entry point loads the library with [`process.dlopen`](https://nodejs.org/docs/v26.15.1/api/process.html#processdlopenmodule-filename-flags), checks it and passes the path to a [worker thread](https://nodejs.org/docs/v26.15.1/api/worker_threads.html). The worker opens the library in its own Node environment. The main thread checks the reply before saving JSON.

### Browser

[The page](example/shared/index.html) loads [worker.mjs](example/shared/worker.mjs) over HTTP as a module worker. The worker uses `postMessage` to return the same fixture summary and the JavaScript timings. The page displays them and terminates the worker. The browser supplies its own engine. Node imports are confined to the native branch. [Run in three browsers](docs/browser.md).

### Mobile

Both shells keep the UI on the main thread. A separate thread calls [the C++ host](example/embed.h) with writable argument storage for `node::Start`. Node runs its own event loop and worker. The shell reads the result after Node returns. A failed launch or missing result is an error.

| Host | Start and storage | Native libraries |
|---|---|---|
| [Android](docs/mobile.md#android) | [Activity](example/android/Host.java) copies modules from APK assets into app storage. A process-wide job runs the [JNI bridge](example/android/main.cpp). Reopening the Activity reuses that job. | `libhost.so`, `libnode.so`, `libc++_shared.so`, `libcounter.so` |
| [iOS](docs/mobile.md#ios) | [UIKit host](example/ios/main.mm) runs the modules from its bundle on an `NSThread`, writes under Application Support and updates the label on the main queue. | `NodeMobile.framework` and `Counter.framework`, built separately for Simulator and device |

This sample completes **one job per process**. A long-running app must also handle backgrounding, cancellation, input and shutdown. Test these in the actual host.

### Data, ownership and errors

1. [The fixture](example/shared/measure.mjs) generates 600 synthetic intervals. The expected median, p95 and p99 are 16, 26 and 53. Exactly 44 samples exceed 20 ms. These values check correctness.
2. [The timed workload](example/shared/benchmark.mjs) creates a separate `Uint16Array` view with a nonzero offset. Each round alternates the order of the JS and C batches on native hosts. Each scan changes one threshold case and verifies the answer. A mismatch stops the run.
3. [The C add-on](example/count.c) reads the supplied view during the synchronous call and returns a count. JavaScript owns the buffer. No pointer or JS handle survives the call. The entry point checks offsets, an empty view and a wrong element type.
4. [The checker](test/check.mjs) verifies saved reports. [The report generator](test/report.mjs) turns the observations into [tables and charts](docs/performance.md). It can replay recorded data without a device.

### Building the native stack

```mermaid
flowchart TD
    Pin["Version, source digest, flags and target patches"] --> Make["build.sh · check recipe and output hashes"]
    Make -->|Verified hit| Runtime["Runtime for one target"]
    Make -->|Miss| Source["Verify archive and apply patches"]
    Source --> Compile["Compile and stage files and license"]
    Compile --> Runtime
    API["Pinned headers + count.c"] --> Ext["Compile add-on for the same ABI"]
    Runtime --> Host["Package host, runtime, add-on and ES modules"]
    Ext --> Host
    Host --> Test["Launch host and check output"]
    Test --> Report["Keep raw observations and regenerate report"]
```

[Build flags](runtime/without.txt) trim the runtime. [The cache](runtime/cache.sh) checks recipe inputs, output files, executable modes and hashes. Start from a clean build directory after changing the SDK or toolchain. [Cache tests](test/cache.sh) and [patch checks](test/patches.sh) cover different failure modes.

The mobile host uses the version-specific [Node C++ entry point](https://github.com/nodejs/node/blob/v26.15.1/src/node.h). The add-on uses [Node-API 8](https://nodejs.org/docs/v26.15.1/api/n-api.html), which provides ABI stability for that API. Compile separately for each OS, architecture and SDK. [Node build details](docs/node.md) describe the dependency and upgrade checks.

### One native source for five systems

The counter shows the smallest possible add-on. [The image add-on](docs/image.md) shows how to organize a larger one. A C++ core knows nothing about Node.js. A thin binding checks arguments and passes memory. One CMake file builds a separate binary for each system.

```mermaid
flowchart LR
    JS["JavaScript caller · main thread or worker"] --> API["Node-API 8 binding"]
    API --> Core["C++17 core"]
    Core --> Mac["macOS · run"]
    Core --> Linux["Linux · run in a container"]
    Core --> Win["Windows · linked only"]
    Core --> Android["Android · linked only"]
    Core --> IOS["iOS · linked only"]
```

The guide explains [why each target needs its own binary](docs/image.md#why-one-source-and-one-binary-per-target), [thread and ownership rules](docs/image.md#threads-and-ownership) and [problems per system](docs/image.md#troubleshooting).

### One TypeScript source, compiled where there is no JIT

An add-on written in C++ is a second implementation to maintain. Where the expensive code is numeric TypeScript, a compiler can produce the native library from the same file. [The recipe](docs/compile.md) covers the exported calls, the memory shared with the host, the build for each target and the byte comparison with Node.js.

## Pick a build

Commands below assume Bash on Apple silicon and the tools listed on each platform page. **Build one target at a time**. Run `./test/cache.sh` and `./test/patches.sh` before a long compile. The latter downloads and verifies the Node.js archive. A full compilation can take tens of minutes and many gigabytes.

| Target | Build the runtime | Build and exercise the sample | Evidence |
|---|---|---|---|
| [Desktop · macOS arm64](docs/desktop.md) | `./build.sh mac` | `./example/mac.sh` | Native process |
| [Browser](docs/browser.md) | Serve `example/shared` | `node test/browser.mjs` after Playwright setup | Three headless engines |
| [Android arm64-v8a](docs/mobile.md#android) | `./build.sh android` | `./example/android.sh && ./test/android-emulator.sh` | Debug APK on API 35 emulator |
| [Android arm64-v8a, small](docs/small-android.md) | `./build.sh android-small` | Your own app | Separate application on a tablet |
| [iOS Simulator arm64](docs/mobile.md#ios) | `./build.sh ios-simulator` | `./example/ios.sh ios-simulator && ./test/ios-simulator.sh` | iPhone 17 Simulator |
| [iOS device arm64](docs/mobile.md#ios) | `./build.sh ios` | `./example/ios.sh ios` | Link and binary layout only |

The counter was compiled against existing builds of the pinned runtime. The [test record](RESULTS.md) distinguishes these live runs, patch checks, fixture replays and pending clean builds. Windows has no measured results here. The [OpenXR example](docs/openxr.md) ran on a phone. Other physical devices appear only with the separate application: [comparisons](RESULTS.md#application-comparisons), [compiled TypeScript](docs/compile.md#in-a-whole-application), [iOS runtime settings](docs/ios-runtime.md) and [graphics on phones](docs/phone-graphics.md). To try the sample on your own iPhone, [sign and install it](docs/mobile.md#install-on-your-own-iphone).

### Image add-on

These builds need no Node.js runtime build. The [full matrix](docs/image.md#build-matrix) says what each status means.

| Target | Command | Status |
|---|---|---|
| macOS arm64 | `./example/image/build.sh mac` | Built, loaded and run |
| Linux arm64 | `./example/image/build.sh linux-container` | Built, loaded and run |
| Linux x64 | `./example/image/build.sh linux-x64-cross` | Run under CPU emulation |
| Windows x64, mingw-w64 | `./example/image/build.sh windows-mingw` | Linked only |
| Windows x64, MSVC | [Recipe](docs/image.md#windows) | Not run |
| Android arm64-v8a | `./example/image/build.sh android` | Linked only |
| iOS device and Simulator | `./example/image/build.sh ios` or `ios-simulator` | Linked only |

### Compiled TypeScript

These builds need no Node.js runtime build either. [The recipe](docs/compile.md#run-it) lists the tools.

| Target | Command | Status |
|---|---|---|
| macOS arm64 | `./example/compile/build.sh mac` | Built and run, same samples as Node.js |
| iOS Simulator arm64 | `./example/compile/build.sh ios-simulator && ./test/compile-simulator.sh` | Built and run, same samples as Node.js |
| iOS device arm64 | `./example/compile/build.sh ios` | Linked only |
| Android arm64-v8a | `./example/compile/build.sh android` | Built and run on a tablet, same samples as Node.js |

Without a JIT, the compiled example needs 25 times less processor time on a Mac and 46 times less on that tablet. With a JIT there is no difference worth the trouble. In a separate iOS app on a physical iPhone X, compiling the audio engine this way raised whole sessions from about 16 to 28 frames per second and removed every audio callback that ran past its deadline. [Figures and limits](docs/compile.md#what-we-measured)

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

## Graphics application

The [case study](docs/case-study.md) follows a long-running application with a shared JavaScript entry point, UI components, simulation and rendering code. It shows where the small worker pattern fits into a larger system. The diagram describes that application. The build commands above produce the independent counter sample.

```mermaid
flowchart TB
    Web["Browser · page and browser APIs"] --> Shared["Shared JavaScript application"]
    Desk["macOS · Node executable"] --> Host["Native adapters · events, storage, files, frames"]
    Phone["Android and iOS · embedded Node"] --> Host
    Host --> Shared
    Shared --> UI["UI components and styles"]
    UI -->|Web| DOM["Browser DOM and layout"]
    UI -->|Native| Layout["Worker · layout, text and image preparation"]
    Layout -->|Draw data| Paint["Overlay and compositing"]
    Layout --> CPU["Image operations"]
    Paint --> CPU
    CPU -->|Enabled at build time| Addon["Node-API · C++ image library"]
    Shared --> Scene["Simulation and scene renderer"]
    Scene -->|Web| WebGPU["Browser WebGPU or WebGL 2"]
    Scene -->|Native| Device["Dawn · shared WebGPU device"]
    Paint --> Device
    Device --> Surface["SDL window or mobile surface"]
```

| Layer | Desktop and mobile | Browser |
|---|---|---|
| Startup | A small launcher loads packaged modules and installs platform adapters before starting the application. | The page provides the environment and calls the shared entry point. |
| Input, audio and storage | SDL routes input. A native Web Audio implementation drives sound. Host files hold persistent data. | Browser events, Web Audio and browser storage |
| UI and frames | A worker lays out menus with Takumi. Drawing instructions and buffers return to the main thread. The overlay shares the scene's GPU device. | Browser layout, painting and frame scheduling |
| Computation | macOS and Android use V8 with native WebAssembly. In the iOS `--jitless` build, known physics and layout modules are translated ahead of time with `wasm2c`. | The browser owns JavaScript and WebAssembly execution. |
| GPU preparation | iOS prepares texture levels and [Metal libraries](docs/metal.md) at build time for each SDK. Other backends require their own measurements. | The browser and graphics driver control pipeline creation. |

### Which work belongs in C++

On iOS, a stateless image library decodes WebP, resizes images, rasterizes masks and overlapping outlines, blends pixels and reduces overlay images. A Node-API binding validates typed arrays and dimensions and returns pixels or writes into the supplied destination. The host chooses the packaged binary. The algorithms need no UI, storage or GPU access. Keep contour packing, buffer lifetime and rounding in the correctness tests.

The first portability experiment timed **only** decode, resize and mask generation. The same three output buffers matched by digest on every iteration. The other operations need their own evidence.

| Host | JS + Wasm elapsed | Native elapsed | JS + Wasm CPU | Native CPU |
|---|---:|---:|---:|---:|
| macOS arm64 | 68.60 ms | 22.88 ms | 61.06 ms | 19.89 ms |
| Android emulator arm64 | 112.22 ms | 57.49 ms | 86.89 ms | 33.62 ms |

These are medians of 32 warm iterations per implementation. The emulator ran on the same Mac. [Method and inputs](docs/case-study.md#image-work--macos-and-android) · [Raw image observations](evidence/case-study/image-work.csv)

### Moving the library to desktop and Android

[The application results](RESULTS.md#application-comparisons) compare whole packaged programs with and without a shared C++ image library, on a desktop and on a physical Android phone. The design separates a C++17 core from the Node-API binding and platform packaging. A desktop `.node` module, Android shared object and iOS framework must each match their runtime. Windows and Linux require separate builds and tests. [The image add-on](docs/image.md) applies this structure to an independent example. The browser continues to use web APIs.

Start with a packaged desktop baseline. Measure each candidate against the same application, settings and inputs in alternating order. Check raw pixels and deterministic state, then compare time to an interactive screen, frame intervals, CPU, peak memory and package size. Repeat on Android. Switch each validated operation at build time and remove the superseded production path. Keep historical measurements and tests. A missing required library must fail the build or launch. A fast isolated loop alone cannot decide the change.

### Full application results


The separate [application case study](docs/case-study.md) follows image decoding, Node-API drawing loops, texture preparation and Metal compilation. In [six alternating installations](docs/case-study.md#with-the-integrated-outline-change) on one booted iOS Simulator, median time through the menus to a live session fell from **17.030 to 5.882 seconds**. Both versions used the same Node.js runtime. These are measurements of one application on the Mac. The [full sessions on newly created simulators](docs/case-study.md#full-application-runs) and [a visually incorrect build](docs/case-study.md#why-a-fast-run-was-rejected) show why a single timing can mislead.

## What to take into another project

1. Start with [the worker](example/shared/worker.mjs) and replace [the calculation](example/shared/measure.mjs) with a deterministic operation from your app. Keep filesystem and UI dependencies at the host boundary.
2. Run the same fixtures in a browser and in Node. Confirm offsets, empty input, errors and numeric precision. A matching screenshot alone cannot establish numeric parity.
3. Time the costly loop with [the paired benchmark](example/shared/benchmark.mjs). Only move work into [the add-on](example/count.c) if the effect survives real inputs and call overhead.
4. Choose the [Node features and patches](docs/node.md) your application needs. Compile each native dependency for the selected target. Keep the JavaScript source, toolchain inputs and dependency notices together.
5. Own startup, interruption, cancellation and recovery in your host. This example completes one finite job per process. Long-running engines need a lifecycle design and tests on real hardware.

## Limits that change a design

* **iOS** uses a reduced, JIT-less V8 build. Numeric JavaScript is slow there. [Compile it ahead of time](docs/compile.md) or move it into an add-on. Lite mode also shrinks V8's young generation to 1 MiB. [Set it back](docs/ios-runtime.md#give-v8-a-normal-young-generation). The native WebAssembly probe fails by design. Audit packages that select a WebAssembly backend at import time.
* **Android and macOS** passed the small WebAssembly validation probe. This alone gives no compatibility guarantee for a particular engine, npm module or native binary.
* **Browser** code has no Node runtime or native add-on. Keep the shared module graph free of unconditional `node:` imports.
* **Distribution** requires your own signing, policy review and dependency inventory. Read [the provenance notes](NOTICE.md) before shipping a derivative.

## License

Original code and documentation are available under the [Apache License 2.0](LICENSE). Third-party components retain their own licenses. See [NOTICE.md](NOTICE.md) for per-patch attribution and distribution considerations.
