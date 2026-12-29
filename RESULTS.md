# Performance and verification report

**Recorded 26 December 2026** · [Measured tables and charts](docs/performance.md) · [Image add-on tables](docs/image-performance.md) · [Graphics case study](docs/case-study.md) · [Build recipes](README.md)

## What the results answer

Can one worker run the same deterministic computation across native and web hosts? How much does a batched C loop cost compared with the JavaScript implementation in the same process? Which build and packaging checks have been exercised? The evidence below addresses these questions separately.

## Test environment

| Execution target | Environment | Worker and counter | Native WebAssembly probe |
|---|---|---|---|
| Desktop | macOS 26.3 arm64, Apple M2 Pro, 32 GiB | Node.js 26.15.1 and Node-API 8 | Validated empty module |
| Browser | Chromium 160.0.8195.19 on macOS | Module worker, JavaScript only | Outside test |
| Browser | Firefox 162.0 on macOS | Module worker, JavaScript only | Outside test |
| Browser | WebKit 27.2 on macOS | Module worker, JavaScript only | Outside test |
| Android | API 35, Android 15, Google APIs arm64-v8a emulator, 2 virtual cores, 2 GiB | Debug APK, JNI, Node.js 26.15.1 and Node-API 8 | Validated empty module |
| iOS | Xcode 26.2, iPhone 17 Simulator, iOS 26.2 arm64 | UIKit, Node.js 26.15.1 and Node-API 8 | Absent in this build |
| iPhoneOS | arm64, deployment target 16.4 | Linked app and two frameworks | No runtime test |

The sample was compiled against existing builds of the pinned runtime. The platform build scripts are supplied for inspection and reconstruction. A complete clean compilation of each Node runtime with the extracted scripts remains unverified. The live consumer checks use actual app processes and browser workers. Physical hardware measurements of this sample are pending. Physical devices appear with the [OpenXR example](docs/openxr.md) and with the separate application, for example in [graphics on phones](docs/phone-graphics.md).

### Runtime file sizes

These are the uncompressed files actually used by the examples before packaging. The small Android library is not used by the example ([its page](docs/small-android.md)). The rows exclude app code, add-ons, signing overhead, other frameworks and assets. Download size, installed footprint and memory usage require separate measurements.

| Target | File under `out/` | Bytes | MiB |
|---|---|---:|---:|
| Desktop | `mac/node` | 94,909,704 | 90.51 |
| Android | `android/libnode.so` | 79,154,728 | 75.49 |
| Android | `android/libc++_shared.so` | 9,290,184 | 8.86 |
| Android, small | `android-small/libnode.so` | 32,162,616 | 30.67 |
| iOS Simulator | `ios-simulator/NodeMobile.framework/NodeMobile` | 35,855,024 | 34.19 |
| iOS device | `ios/NodeMobile.framework/NodeMobile` | 35,707,376 | 34.05 |

To remeasure a runtime, run `wc -c < out/mac/node` or substitute the path in the table. Divide bytes by 1,048,576 to get MiB.

## 1. Correctness before timing

[The fixture](example/shared/measure.mjs) generates a fixed distribution and uses nearest-rank percentiles. All six executing environments returned these values. They are **synthetic input statistics**, independent of how fast the host runs.

| Elements | p50 of fixture | p95 of fixture | p99 of fixture | Values strictly over 20 |
|---:|---:|---:|---:|---:|
| 600 | 16 | 26 | 53 | 44 |

The native checks load a C extension in the main environment and in the worker. They verify the type, empty input, an offset view, the threshold of 20 and the worker's response. A tiny WebAssembly probe uses `WebAssembly.validate` with the header of an empty module. This cannot establish that an arbitrary application module instantiates or executes.

## 2. Live worker performance

**[Open the complete measured tables, three Mermaid charts and raw data](docs/performance.md).** Each process times [the same operation](example/shared/benchmark.mjs) within a worker. For a second workload see [the application case study](docs/case-study.md), including slower tails and an inconclusive thread-count experiment.

1. Fill a 131,072-element `Uint16Array` view starting two bytes into a buffer. Each batch calls a counter 32 times, for 4,194,304 elements visited. Change the first value between 20 and 21 and check every answer.
2. Run four warm-up rounds. Keep the next 32 rounds. Each native round includes both JS and C. Alternate their order to reduce ordering effects. Browsers run the JS variant.
3. Record elapsed time in milliseconds with `performance.now()`. Include the loop, argument boundary, 32 calls and correctness checks. Exclude module loading, launch, worker startup, input construction, result messaging, disk I/O, rendering and signing.
4. Sort a copy of the samples. For 32 values take the mean of observations 16 and 17 for the median and observation 31 for p95. Report the maximum. For each native round divide JS time by C time and take the median of those paired ratios.

### What changed on a repeat run

The second series used fresh processes and fresh virtual devices on the same Mac. The worker, batch size and packaged runtime versions matched the first series. The checkout and build output locations changed. The Android virtual device used an external drive in both sessions. Both emulator runs reported 4,096-byte pages.

* Android JS moved from 3.531 to 16.437 ms per batch. The C median moved from 0.625 to 0.617 ms. The two runs cannot isolate a cause for the JS variation.
* iOS Simulator JS moved from 166.248 to 177.226 ms, with C at 0.645 and 0.622 ms. Simulator startup created substantial host contention in both sessions. The host one-minute load average reached about 87 around the first run and exceeded 180 during the second simulator boot. These are deliberately retained as observations under load.
* A fresh run on macOS kept the JS median near 3.3 ms, while its maximum changed from 32.794 to 3.850 ms. Inspect the tails before choosing a latency budget.

This is a low-level benchmark with correlated samples. Pairing helps with ordering effects. Scheduling can still affect the two implementations differently. Browser timers can have coarse precision. The data do not measure app startup, energy, UI smoothness or the performance of a physical phone. Do not extrapolate these ratios to an entire application.

### What changed in a graphics application

A real application can spend most of its startup time outside the JavaScript engine. Use the [graphics measurements](docs/case-study.md) to decide what to isolate. The input files and renderer are application-specific. This repository publishes the numerical records and checks for that workload, alongside the separate runnable worker example.

| Question | Observed on this Mac | What to check in another project |
|---|---|---|
| Is the bottleneck in a CPU loop? | Median process CPU for decoding, resizing and masking fell from 61.06 to 19.89 ms on macOS and from 86.89 to 33.62 ms on the Android emulator. | Include argument conversion and compare the exact output before adopting [Node-API](example/count.c). |
| Is the renderer compiling the same work at every launch? | The iOS Simulator trace contained 104 library requests for 87 unique sources. | Separate calls by phase. Check the [Metal recipe](docs/metal.md) if the application owns its renderer. |
| Can an apparently faster build lose part of its UI? | A build with a median below ten seconds lost its position and lap indicators in 12 of 18 samples. | [Reject the series](docs/case-study.md#why-a-fast-run-was-rejected) and test the live display separately from deterministic state. |
| Do a native desktop path and the browser still agree? | In [50 screen pairs](docs/case-study.md#cross-check-a-desktop-host-and-a-browser), all per-screen limits passed and all 20 recorded states agreed. | Match the state before comparing RGB values. Give small but important regions their own thresholds. |

For end-to-end startup, compare [fresh simulators](docs/case-study.md#full-application-runs) and [fresh installations in an already booted simulator](docs/case-study.md#same-simulator-comparison) separately. Neither series measures a physical phone.

### Full sessions and repeated installations

| Application on iOS Simulator | Observations | Median startup |
|---|---:|---:|
| Original version on one booted simulator | 3 re-installs | 17.030 s |
| Integrated changes on that simulator | 3 re-installs | 5.882 s |
| Intermediate version with the display restored | 3 full runs on new simulators | 11.049 s |
| Integrated changes with a pre-build host load below 10 | 3 full runs on new simulators | 10.294 s |

These four rows describe a private application running on the Mac. The experiment keeps the Node version, render scale and in-app timer constant. The pre-build load condition and the native stroke implementation changed together between the two full series. The [controlled stroke tests](docs/case-study.md#drawing-overlapping-outlines-with-node-api) isolate their drawing cost.

## 3. Reproduce the analysis

From the repository root, using the developer Node.js installation, run the following. They validate saved evidence and regenerate the measured report. Use Bash for brace expansion.

```sh
node test/check.mjs evidence/{mac,android,ios-simulator}/result.json evidence/browser/*.json
node test/report.test.mjs
node test/case-study.test.mjs
node test/report.mjs | diff -u docs/performance.md -
node test/image-report.test.mjs
node test/application.test.mjs
```

For new timings, run all [four platform examples](README.md#pick-a-build) and use `node test/report.mjs .build`. Use `node test/report.mjs evidence` or `node test/report.mjs evidence/repeat` to print a single recorded session. The default generator validates both sessions, then prints the first distribution and the side-by-side medians. A replay verifies consistency of captured data and cannot attest to the device that produced it.

## 4. Packaging and failure cases

| Check | What was verified | What remains |
|---|---|---|
| [Patch application](test/patches.sh) | 12 iOS and 2 Android patches on separate clean copies of touched Node files with zero fuzz | Clean build of each runtime and review at each upgrade |
| [Cache](test/cache.sh) | No Git checkout needed, changed recipe, stale marker, missing or altered files, permission loss | External SDK and base image changes require a clean build |
| [Host validation](test/check.mjs) | Reject wrong host, missing fields, synthetic-only reports and invalid timings | Independent device provenance |
| [Worker tests](test/timing.mjs) | Worker replies, exact typed array offset and alternating threshold, wrong answer rejected | Real application input sizes |
| [Binary layout](evidence/layout.txt) | Six Apple arm64 Mach-O checks with SDK platform and minimum OS 16.4, simulator signature, four APK libraries, APK signature and 16 KB ZIP alignment | Signed iPhone app and actual 16 KB Android device |
| [Graphics case study](test/case-study.test.mjs) | Recompute image statistics, startup order, shader totals and full-run times from the CSV files. Keep the rejected series visible. | Visual inspection and private app builds require the original application |
| [Statistical tests](test/report.test.mjs) | Even and odd median, nearest rank p95, pairing, missing and invalid observations | More sessions, other hardware and thermal states |

Two regression cases are especially easy to miss. A report copied from a Mac once passed in an Android folder. A cached executable with the correct digest lost its execution bit and was still accepted. Both cases now have explicit negative tests. The ELF checker also reads the complete header before matching the machine type, avoiding a false failure from a closed output pipe.

## 5. Image add-on

[The image add-on](docs/image.md) is a separate runnable workload with its own C++ core and JavaScript implementation. **[Open its measured tables](docs/image-performance.md).** All inputs are generated, so anyone can repeat the measurement.

1. Start eight fresh processes in the order A B B A B A A B, with JavaScript as A and C++ as B. Alternating the order spreads slow changes of the machine over both.
2. In each process run every case 12 times. Drop the first four as warm-up. This leaves 32 samples per implementation and case.
3. Time a batch of calls with `performance.now()` and `process.cpuUsage()`. Include argument checks and result allocation. Exclude input creation, library loading and hashing.
4. Compare a digest of every output. One different byte stops the run.
5. Save every sample, including the warm-up, with the toolchain and the system load. [The report test](test/image-report.test.mjs) recomputes the page from these files.

The cells show the JavaScript median divided by the C++ median. Values above 1 favor C++.

| Work per call | macOS | macOS, repeat | Linux container |
|---|---:|---:|---:|
| Premultiply 1280 × 800 | 1.83× | 1.84× | 1.87× |
| Downscale 1280 × 800 to 480 × 300 | 4.18× | 4.16× | 4.30× |
| Coverage 1200 × 700, 1,024 points | 1.14× | 1.15× | 1.57× |
| Premultiply 4 × 4 | 0.75× | 0.75× | 0.58× |

Downscaling is the clear candidate for C++ here. Coverage gains so little on macOS that the extra builds may not be worth it. For 16 pixels the call itself costs more than the work, so JavaScript wins.

All sessions ran on the same M2 Pro Mac. The Linux container ran in a virtual machine with six CPUs. The Mac was in normal use with other programs open. We dropped a session if the load was 12 or higher, if a compiler was running, or if other programs repeatedly used about two cores or more. This rule does not look at the results. The kept sessions still contain slow samples, visible in the p95 and maximum columns. Nothing here describes a phone, Windows or an x64 processor.

| Check | What was verified | What remains |
|---|---|---|
| [Parity](test/image.test.mjs) | 13 tests on macOS arm64, Linux arm64 and Linux x64 under emulation, including two workers | Windows, Android, iOS and an x64 processor |
| [Sanitizers](test/image-linux-more.sh) | The same tests with address and undefined behaviour checks on Linux arm64 | Other targets |
| [Binary layout](test/image-layout.sh) | Format, CPU, registration symbol, dependencies, 16 KB ELF segments, Apple platform, minimum system and signature of seven libraries | Loading in a packaged mobile or Windows application |
| MSVC recipe | Nothing yet | Build and test on Windows |

### Application comparisons

An isolated loop cannot show whether a whole application gets faster. For that we took the graphics application of [the case study](docs/case-study.md), a program with a 3D scene, its own interface and sound. We replaced its WebAssembly image decoder and JavaScript drawing routines with one C++ library and compared packaged builds of the same source. The library is private and separate from the example here. [All launches](evidence/case-study/application-library.csv) are recorded.

Order: A B B A, then B A A B, with the reversed order for the second Android series. State hashes and two fixed frames were identical byte for byte before and after, on both systems.

| Measurement | Before | After | Launches per version |
|---|---:|---:|---:|
| Desktop, start to interactive 3D scene, median | 4,656 ms | 4,425 ms | 8 |
| Desktop, peak resident memory in a whole session, median | 902 MB | 853 MB | 4 |
| Desktop, frame interval p99 in a whole session, median | 9.38 ms | 9.38 ms | 4 |
| Android phone from 2017, start to interactive 3D scene, mean | 22.3 s | 20.6 s | 8 |
| Android phone from 2017, slowest interface layout per launch, median | 1,039 ms | 671 ms | 7 and 6 |

* **Desktop.** An Apple M2 Pro. The start is about 5% faster, memory falls by about 49 MB, and frame pacing does not change. In the start-only series the slowest launch with the library beat the fastest one without it. In the whole sessions the ranges overlap.
* **Android.** A physical phone with Android 15. The version with the library was faster in all four blocks, by 0.9 to 2.9 s. Single launches of the old version already differ by 6 s, so treat the start as a likely gain and the layout as the clear one. In three of the sixteen launches the graphics driver stopped the application after the scene had appeared. That happened with both versions and has a different cause, described below.
* **Decision.** The library replaced the old routines on every native target. The old ones remain as the reference for tests.

### What the phone showed about graphics

Three observations from the same application, useful for anyone who embeds a WebGPU implementation on Android. They describe individual devices, not whole families of chips.

| Observation | Measurement |
|---|---|
| **Two images for the window make the CPU and the GPU take turns.** With FIFO presentation the implementation asked for two. A mode with three let the work overlap. | Tablet with a Mali-G51: 160 and 166 ms per frame with two images, 84 and 86 ms with three. A tablet from 2022 with an Adreno 730 showed no difference. |
| **A shader that reads several storage buffers can hang an old driver.** Turning off the added bounds checks stopped the hang. That switch also changes checks in the driver, so the exact cause is open. Passing the data as vertex attributes and textures solved it without removing any check. | Phone with an Adreno 540 and a driver from 2019: GPU hangs in 20 of 22 launches before, none in 28 after. |
| **An emulator says nothing about a phone's GPU.** The same build ran a whole session at 60 frames per second in the Android emulator on a Mac. | About 3 to 5 frames per second on the 2017 phone before these changes. |

## 6. TypeScript compiled ahead of time

[The recipe](docs/compile.md) runs one TypeScript synthesizer in three ways: Node.js with its JIT, Node.js with `--jitless`, and a native library made from the same file. The first two execute the same stripped JavaScript.

1. Play the same generated input for 20 s of sound, once to warm up and once for the figure, in a fresh process.
2. Alternate the ways as A B C C B A: four times on the Mac, twice on the fast cores of an Android tablet. On its slow cores Node.js without a JIT was left out, because one run takes over two minutes.
3. Record processor time of the process in Node.js and of the calling thread in the C host.
4. Compare all 1,920,000 samples byte for byte in [a separate test](test/compile.test.mjs).

| Where | Node.js without a JIT | Node.js with a JIT | Compiled | Runs of each |
|---|---:|---:|---:|---:|
| Apple M2 Pro | 161.1 (157.7 to 168.1) | 6.2 (6.1 to 6.5) | 6.3 (6.3 to 7.0) | 8 |
| Android tablet, fast cores | 989.8 (987.8 to 991.1) | 23.1 (23.1 to 23.1) | 21.6 (21.6 to 21.6) | 4 |
| Android tablet, slow cores | not run | 55.2 (54.8 to 55.5) | 54.3 (54.2 to 54.3) | 2 and 3 |

| Check | What was verified | What remains |
|---|---|---|
| [Same samples](test/compile.test.mjs) | Compiled, with a JIT and without one on macOS arm64 | More inputs |
| [iOS Simulator](test/compile-simulator.sh) | Same bytes as Node.js on the Mac, iPhone 17 Simulator with iOS 26.2 | The example on a physical iPhone. [An application's sessions there](docs/compile.md#in-a-whole-application) are recorded |
| Android tablet | Same bytes as Node.js on the Mac, Android 10, from the adb shell | Inside an app, with an audio device |
| iOS device | The example links for arm64, iOS 16.4 | Running it there |
| [Boxed numbers](test/compile-boxes.mjs) | No call of the audio thread can box one, read from the compiler's LLVM text at every build | Other kinds of allocation |

## Release questions

Can the app survive interruption and process death? Does it run on the oldest supported OS? Are release signing, native dependencies, notices and store requirements satisfied? Are there measurements from real devices under the intended load? These questions still require product-specific evidence. See [mobile deployment](docs/mobile.md) and [maintenance](docs/node.md#upgrading-the-runtime).
