# Field notes · what changed in a graphics application

[Overview](../README.md) · [Runnable benchmark](performance.md) · [Protocol](../RESULTS.md)

These are additional observations from a graphics application that motivated the recipes. They provide a second workload for interpreting Node.js performance. Only numeric records are shared. The original application, inputs, graphics stack and native image kernels are outside this repository. **Use the worker benchmark for a fully available workload.**

All runs used a Mac with an M2 Pro, 32 GiB of RAM and macOS 26.3. The Android emulator and iOS Simulator used the Mac's processor. No physical phone, battery or thermal figures are reported.

## Image work · macOS and Android

The input was a 1280 × 778 WebP image. Each iteration decoded the image, resized it to 1230 × 748 and rasterized a 1200 × 700 coverage mask from a 1,024-point outline. The reference path used a WebAssembly decoder and JavaScript for the resize and mask. The candidate used a native decoder, resize and mask exposed through Node-API. A digest over all three output buffers agreed across every recorded iteration. That evidence covers this input and these versions only.

| Host running Node.js 26.15.1 | Implementation | Median CPU (ms) | Median elapsed (ms) | p95 elapsed (ms) | Max elapsed (ms) |
|---|---|---:|---:|---:|---:|
| macOS arm64 | Wasm + JS | 61.06 | 68.60 | 150.95 | 154.65 |
| macOS arm64 | Native | 19.89 | 22.88 | 34.75 | 44.82 |
| Android 15 emulator arm64 | Wasm + JS | 86.89 | 112.22 | 408.70 | 419.93 |
| Android 15 emulator arm64 | Native | 33.62 | 57.49 | 140.66 | 310.73 |

```mermaid
xychart-beta
    title "Image workload · median process CPU time"
    x-axis ["Mac Wasm + JS", "Mac native", "Android emu Wasm + JS", "Android emu native"]
    y-axis "Milliseconds" 0 --> 100
    bar [61.06, 19.89, 86.89, 33.62]
```

[All iterations](../evidence/case-study/image-work.csv) include warm-ups. Each system ran eight processes in order **A B B A B A A B**, with A as the reference. Each process ran nine iterations. Discard iteration 0, keep 32 observations per variant and use the mean of the two middle values for the median. The p95 is the 31st of 32 ordered values. CPU is the user plus system delta of [`process.cpuUsage()`](https://nodejs.org/docs/v26.15.1/api/process.html#processcpuusagepreviousvalue). Elapsed time uses `performance.now()`. Input setup, initialization and output hashing are outside the timed interval. The CSV preserves elapsed times to 0.01 ms and CPU deltas to 0.001 ms.

CPU medians fell by about 67% on macOS and 61% in the Android emulator. A slower elapsed-time tail remains visible. In an earlier exploratory Android run one stall lasted about 21 seconds. The table describes the subsequent complete paired series. Repeat on actual devices and check full-application timing before accepting another native dependency.

## Startup · iOS Simulator

The metric below runs from the application trial's timer to a ready scene with a live session. It includes a scripted route through the menus with existing save data. It excludes process startup and initial module imports. Different installs used the same booted simulator. The frame window is the next eight seconds. Use this evidence to prioritize experiments. The Mac had substantial concurrent load, each comparison has two observations per variant, and the measurements cannot establish a device speedup.

| Experiment | Order | Time to ready scene (s) | Mac 1-minute load at start | Frame interval p95 (ms) |
|---|---|---:|---:|---:|
| Drawing loops in JS | A1 | 17.123 | 25.85 | 19.63 |
| Drawing loops via Node-API | B1 | 16.254 | 45.70 | 18.78 |
| Drawing loops via Node-API | B2 | 16.118 | 49.43 | 19.36 |
| Drawing loops in JS | A2 | 17.640 | 47.44 | 17.88 |
| Two compiler threads | A1 | 12.393 | 21.89 | 19.36 |
| Four compiler threads | B1 | 15.265 | 25.31 | 18.61 |
| Four compiler threads | B2 | 15.677 | 26.28 | 19.06 |
| Two compiler threads | A2 | 21.190 | 32.17 | 18.35 |

[Raw simulator sequence](../evidence/case-study/simulator.csv) includes end load, frame counts, long frames and peak reported memory. In the first comparison, only the foreground drawing loops moved to native code. In the second, the graphics backend's worker count changed. More threads did not produce a repeatable improvement. The fastest single run would be a poor forecast for the next one.

## Where the startup time went

The host ran Node.js 26.15.1 with JIT disabled. After moving image work out of interpreted JavaScript, the app was still waiting for its WebGPU backend. A separate [trace of 260 intervals](../evidence/case-study/metal-phases.csv) on the iOS Simulator separated Dawn's translation into Metal Shading Language (MSL), the creation of a Metal library and the creation of render pipeline state.

| Phase | Calls | Sum of call durations |
|---|---:|---:|
| Translate to MSL | 104 | 284 ms |
| Create a library from source | 104 | 18,022 ms |
| Create pipeline state | 52 | 1,922 ms |

The trace reached the ready scene in 16.656 s on the Mac. Calls overlapped across two workers. Summed durations measure time spent inside the calls, including any waits. Adding the rows would overstate elapsed startup time. The `source_group` column assigns equal integers to identical UTF-8 sources within this one trace.

The 104 library calls used **87 distinct sources**. The next experiment packaged those sources as Metal intermediate representation (IR) and looked them up by content. Both B runs found a library for all 104 requests. This diagnostic used the iOS 26.0 Simulator target and Metal 4.0, with per-call timing enabled in the experimental framework. A and B used the same application, Node build, graphics settings and saved-state path. Each run installed a fresh copy on the same booted iOS 26.2 Simulator.

| Experiment | Order | Time to ready scene (s) | Mac 1-minute load at start | Frame interval p95 (ms) |
|---|---|---:|---:|---:|
| Metal source | A1 | 12.794 | 27.87 | 18.64 |
| Bundled Metal IR | B1 | 7.436 | 25.20 | 17.82 |
| Bundled Metal IR | B2 | 7.775 | 23.17 | 18.35 |
| Metal source | A2 | 15.238 | 29.20 | 18.29 |

```mermaid
xychart-beta
    title "Seconds to ready scene on the iOS Simulator, in run order"
    x-axis ["A1 source", "B1 IR", "B2 IR", "A2 source"]
    y-axis "Seconds" 0 --> 16
    bar [12.794, 7.436, 7.775, 15.238]
```

The two means were **14.0160 s and 7.6055 s**, a difference of **6.4105 s (45.7%)**. This is a small, unbalanced-load experiment. It does not predict physical phone speed, battery use, sustained frame rate or a comparison with Safari. The B implementation changed the graphics backend while the embedded JavaScript engine stayed the same.

For a separate compatibility check, the host compiled the same 87 sources for iOS device and Simulator with a 16.4 deployment target and Metal 3.0. One more simulator run reached the scene in 8.323 s. A higher-quality deterministic scene used a different shader set. The normal cache served 30 of its 110 requests and the original compiler handled the rest. A diagnostic build covering all 110 also reproduced the original two PNG files byte for byte and all three simulation state digests. Exercise both hits and misses.

[How to apply this to another renderer](metal.md) · [Raw simulator observations](../evidence/case-study/simulator.csv) · [Check the numbers](../test/case-study.test.mjs)

Run `node test/case-study.test.mjs` to recalculate the image tables, check the A B B A observations against the tables, and count the individual Metal phases. Running the application workload itself requires the separate application.

## Packaging check on both Apple SDKs

Run `xcrun vtool -show-build` on the main executable **and each embedded framework**. A simulator and a device binary can both use arm64 while targeting different SDKs. Compare the platform and deployment target. Check the bundle with `codesign --verify --deep --strict`. Both packages below used local ad hoc signatures. Physical installation requires a matching identity and profile.

| SDK target | Build | Min iOS | Frameworks | Metal libraries | Library bytes | GPU blocks | Regular file bytes |
|---|---|---:|---:|---:|---:|---|---:|
| simulator | trial | 16.4 | 7 | 87 | 1028560 | ETC2 | 96482599 |
| device | app | 16.4 | 7 | 87 | 1026288 | ASTC | 97683270 |

[Package inventory](../evidence/case-study/apple-packaging.csv) for the application case study. The simulator trial includes diagnostics and a player fixture. The device build omits these. Sizes are sums of regular files, including signatures. Check store download size separately.

The texture conversion check compared 18 sheets at 205 mip levels with the existing live transcoder for each target format. Reusing the same conversion path during the build preserved the GPU bytes. An earlier host-side conversion had changed 20 of 23 sampled mip uploads despite matching simulation hashes. That version was discarded.

## Why a fast run was rejected

The [first three trials](../evidence/case-study/initial-runs.csv) took 11.391, 9.805 and 8.443 s. The median of 9.805 s was below the target, but the live position and lap indicators were missing in 12 of 18 screenshots. Both earlier trials lost the entire layer. A separate seeded run still matched its reference images byte for byte because it exercised a different display configuration.

Keep a functional check for each performance path. For this workload the harness captures six images during the race. Check the opaque position seal in the first image, then check the lap ribbon throughout the race, including its change of color on the last lap. Inspect the images by eye too. The position seal deliberately becomes translucent over part of the track. That rules out matching its exact colors on every frame.

A trace showed the display had been initialized at **0 × 0**. There was a race between a layout worker and the first size read. A focus change could reuse the previous layout, then a newly inserted child could accidentally reuse it too. We reproduced the failure with an input-mode change and a deliberately delayed asynchronous reply. The fix keeps focus-only reuse and invalidates the layout on the next structural change. In the controlled test the original read returned 0 × 0 and the corrected read returned 874 × 402 points. Diagnostic runs are excluded from the timing series.

```mermaid
sequenceDiagram
    participant App as UI on the main thread
    participant Cache as Layout cache
    participant Worker as Layout worker
    App->>Cache: Focus changes, geometry stays valid
    App->>Cache: Add a child and read its size
    alt Stale version
        Cache-->>App: No box yet, width and height are zero
        App->>App: Skip the overlay
        Worker-->>Cache: Geometry arrives after setup
    else New version on structural change
        Cache->>Worker: Measure the new document
        Worker-->>Cache: Return the current boxes
        Cache-->>App: 874 by 402 points
        App->>App: Prepare the overlay once
    end
```

For another app, test both operation orders. Send a cosmetic change immediately followed by insertion, and insert a node immediately before a cosmetic change. Run each with a delayed worker response. Check that the first required measurement is valid, existing layout work survives a focus change and no frame blocks on a worker while the user is driving. Keep the delay in the test harness.

## Consecutive runs after restoring the overlay

This build used the iOS 16.4 deployment target and Metal 3.0. It records a short, separate simulator pass on a build cache miss. The timed application received precompiled libraries through its signed bundle. Each of the next runs used a newly created iPhone 17 Simulator with iOS 26.2 on the same Mac. Each includes the earlier native image work, offline texture preparation and Metal libraries.

The median from the trial timer to a live session was **11.049 s**. The timer includes two scripted 300 ms waits. OS startup and initial imports are outside it. The Mac load was measured before launching the app and after removing the temporary simulator. This is a separate series from the short A B B A comparison. All 18 live samples passed the overlay check. Only the simulator was measured.

| Run | Start load | Time to live session (s) | Session (s) | Frames | p95 interval (ms) | p99 interval (ms) | Over 20 ms | Over 50 ms | Peak RSS (MB) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 132.19 | 7.418 | 79 | 4687 | 17.84 | 24.57 | 99 | 0 | 530 |
| 2 | 139.00 | 11.049 | 80 | 4287 | 34.02 | 41.94 | 489 | 32 | 455 |
| 3 | 163.76 | 11.547 | 79 | 3850 | 37.25 | 43.99 | 704 | 21 | 446 |

The [complete measurements](../evidence/case-study/consecutive.csv) include frame work, audio underrun counters and end load. Frame intervals come from an application hook. Intervals spanning the harness screenshots are excluded. Peak RSS is the largest sample, in decimal megabytes. No physical iPhone or Safari comparison is implied.

The second run had 32 intervals over 50 ms. Its p95 frame interval was 34.02 ms, while its p95 main-thread work was 10.65 ms. The two distributions measure different things. The application's own frame pacer reported a switch from divisor 1 to 4 at polling index 56, then back to 1 at index 67. The samples are about a second apart. Its 120 Hz setting describes a scheduling input. The test did not measure display refresh or GPU completion times. The 51 audio underrun events totaled 240.16 ms in this run. Keep these outliers when assessing responsiveness. The third run entered the same mode near polling index 1 and left it near index 22. Its longest interval was 133.6 ms. The logs cannot isolate the cause of these slowdowns.

## Drawing overlapping outlines with Node-API

Profiling the remaining interpreted code exposed another cost. Painting a thick line as independent pieces counts soft edges twice where they overlap. A test with two rectangles sharing a half-covered pixel returned 255 in the ordinary area routine. The stroke reference returned 128. Moving the area call alone would change the picture.

The native version computes the union using the nonzero winding rule. It keeps eight scan lines per pixel row, calculates each crossing in double precision, stores it at the same single-precision boundary as the JS typed array and disables fused multiply-add contraction. It accepts a flat array of coordinates and a second array of contour offsets in a single call per outline. This keeps the JS-side drawing interface unchanged.

On the same booted iOS Simulator a diagnostic build compared the bounds and all 3,158,595 coverage bytes across 255 calls. They matched. We excluded that dual execution from the timed comparison. Next, four clean installations used the same instrumented build, changing only the selected implementation. The accumulated time includes packing the arguments for the native calls. These counters describe the sampled startup work. The session timer also covers other work.

| Order | Implementation | Start load | End load | Coverage (ms) | Time to live session (s) |
|---|---|---:|---:|---:|---:|
| A1 | JS | 5.73 | 5.52 | 692.20 | 6.547 |
| B1 | native | 5.52 | 4.69 | 33.44 | 5.872 |
| B2 | native | 4.69 | 4.02 | 33.38 | 5.860 |
| A2 | JS | 4.02 | 3.74 | 689.55 | 6.557 |

Mean time to a live session fell by **0.686 s** on this Mac. Two observations per path are useful for choosing a candidate. They cannot establish a device speedup. [Verification and timed runs](../evidence/case-study/strokes.csv) include a separate eight-second session for each installation. The integrated version selects the native module at build time on iOS alone.

## Cross-check a desktop host and a browser

When a native graphics path changes, compare a desktop build running Node.js with a headless Chromium build using the same profile, locale, viewport and scripted inputs. In this application the test recorded state identifiers on 20 screens. They all matched. Only then did we interpret the image comparison. The first run exceeded the five-minute reservation for the GPU. The complete run used the same tests with a twenty-minute reservation.

At 1280 × 720, a pixel counts as different if any RGB channel differs by more than 32 out of 255. The stronger check in the CSV uses 96. A small display can disappear while changing only a tiny fraction of the full image. The test also measures the top left 16% of width by 32% of height during live races. Each row gives the share of differing pixels in percent, rounded per screen before summarizing.

| Scope | Pairs | Median (%) | Maximum (%) | Allowed per pair |
|---|---:|---:|---:|---|
| All screens | 50 | 0.65 | 1.97 | Screen-specific |
| Live race | 15 | 0.14 | 0.21 | 0.30% |
| Live race corner | 15 | 0.37 | 0.87 | 1.20% |

All pairs passed their preset limits. [Screen-by-screen results](../evidence/case-study/desktop-browser.csv) include a flag for whether simulation state was available. A blank corner value means the check did not apply. This measures rendering agreement between two desktop paths. It says nothing about mobile frame rates or an exact pixel match between browsers.

## Full application runs

Before the repeat series we set one rule for all three attempts. Wait for the one-minute Mac load to fall below its 10 logical CPUs **before invoking the build command**. Use a populated build cache. Create and boot a fresh Simulator each time, launch as usual and retain all three results. The app timer, automated input, render scale, scene and post-boot launch path stayed the same. Load at app launch can be high again because of simulator boot. The consecutive run table above remains part of the evidence.

The final build used the iOS 16.4 deployment target and Metal 3.0. It records a short, separate simulator pass on a build cache miss. The timed application received precompiled libraries through its signed bundle. Each of the next runs used a newly created iPhone 17 Simulator with iOS 26.2 on the same Mac. Each includes the earlier native image work, offline texture preparation, Metal libraries and native outline coverage. The pre-build load condition and the outline change both differ from the consecutive series. Only the shorter controlled experiment above isolates the outline change.

The median from the trial timer to a live session was **10.294 s**. The timer includes two scripted 300 ms waits. OS startup and initial imports are outside it. The Mac load was measured before launching the app and after removing the temporary simulator. This is a separate series from the short A B B A comparison. All 18 live samples passed the overlay check. Only the simulator was measured.

| Run | Pre-build load | Start load | Time to live session (s) | Session (s) | Frames | p95 interval (ms) | p99 interval (ms) | Over 20 ms | Over 50 ms | Peak RSS (MB) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 4.25 | 110.81 | 10.437 | 79 | 4673 | 17.65 | 24.16 | 60 | 1 | 458 |
| 2 | 9.65 | 74.63 | 9.162 | 78 | 4622 | 17.66 | 24.75 | 78 | 0 | 492 |
| 3 | 9.64 | 91.65 | 10.294 | 78 | 4623 | 17.66 | 24.80 | 90 | 0 | 512 |

The [complete measurements](../evidence/case-study/full-runs.csv) include frame work, audio underrun counters and end load. Frame intervals come from an application hook. Intervals spanning the harness screenshots are excluded. Peak RSS is the largest sample, in decimal megabytes. No physical iPhone or Safari comparison is implied.

### Interpreting the full sessions

```mermaid
xychart-beta
    title "Seconds to a live session on three fresh simulators"
    x-axis ["Run 1", "Run 2", "Run 3"]
    y-axis "Seconds" 0 --> 12
    bar [10.437, 9.162, 10.294]
    line [10, 10, 10]
```

The line is the application’s ten-second simulator target. **1 of 3** runs finished startup below that line. The decision rule uses the median of the three runs. It missed by 0.294 s. Read each run separately when setting a worst-case budget. The p95 frame interval ranged from 17.65 to 17.66 ms. A fast startup alone cannot establish smooth gameplay. Count slow frames and audio underruns as well as startup time.

## Same-simulator comparison

We compared the original application (A) with the combined changes (B) on one already booted iPhone 17 Simulator on the Mac per series. We decided the order before each series. Each trial uninstalled and reinstalled the app, applied the same saved profile, timed the trip through two menus and sampled the next eight seconds. System and GPU caches may persist across installations. These timings answer a different question from the fresh Simulator series above.

### Before moving outlines into native code

| Run | Start load | End load | Time to live session (s) | Frame p95 (ms) | Frame p99 (ms) |
|---|---:|---:|---:|---:|---:|
| A1 | 27.32 | 18.00 | 17.207 | 17.55 | 17.80 |
| B1 | 18.00 | 14.54 | 6.535 | 17.48 | 17.74 |
| B2 | 14.54 | 11.31 | 6.567 | 17.49 | 17.78 |
| A2 | 11.31 | 8.86 | 17.043 | 17.59 | 18.01 |
| A3 | 8.86 | 7.29 | 17.064 | 17.56 | 18.62 |
| B3 | 7.29 | 6.12 | 6.543 | 17.57 | 17.92 |

Median startup was **17.064 s** for A and **6.543 s** for B, a reduction of **61.7%** on this host. [Six installations](../evidence/case-study/installed-runs.csv) used the corrected display with the JavaScript outline routine in B.

```mermaid
xychart-beta
    title "Seconds to live session before the outline change"
    x-axis ["A1", "B1", "B2", "A2", "A3", "B3"]
    y-axis "Seconds" 0 --> 20
    bar [17.207, 6.535, 6.567, 17.043, 17.064, 6.543]
```

### With the integrated outline change

The second series used another booted simulator. The one-minute Mac load was allowed to drop below 10 before beginning this group. No pause was added between its six runs. A stayed the same and B used the full build with native outlines.

| Run | Start load | End load | Time to live session (s) | Frame p95 (ms) | Frame p99 (ms) |
|---|---:|---:|---:|---:|---:|
| A1 | 9.59 | 8.64 | 17.201 | 17.53 | 17.84 |
| B1 | 8.64 | 10.23 | 5.882 | 17.54 | 17.79 |
| B2 | 10.23 | 8.16 | 5.902 | 17.51 | 17.78 |
| A2 | 8.16 | 6.27 | 17.030 | 17.47 | 17.85 |
| A3 | 6.27 | 4.93 | 17.003 | 17.55 | 17.79 |
| B3 | 4.93 | 4.13 | 5.870 | 17.47 | 17.83 |

Median startup was **17.030 s** for the original build and **5.882 s** for the integrated build, a reduction of **65.5%** on this host. All [six opening samples](../evidence/case-study/final-installations.csv) passed the same position and lap checks. These short comparisons change the application bundle and renderer. They cannot isolate an effect of Node.js or predict iPhone speed.

```mermaid
xychart-beta
    title "Seconds to live session with the integrated build"
    x-axis ["A1", "B1", "B2", "A2", "A3", "B3"]
    y-axis "Seconds" 0 --> 20
    bar [17.201, 5.882, 5.902, 17.030, 17.003, 5.870]
```

## Lessons for a port

* **Check the first request.** Trace which image actually blocks the first screen before building an asset cache. Separate decode, resize, mask and compositing. A worker can hide main-thread stalls while leaving total CPU cost intact.
* **Preserve the output.** A first attempt at preprocessing compressed GPU textures matched simulation state but changed 20 of 23 sampled mip uploads. Using the same transcoding path at build time restored all 23. Compare output bytes, frame captures and deterministic state together.
* **Target the GPU format.** The experiment prepared 18 textures with 205 mip levels, using ETC2 for the simulator and ASTC for the intended device path. Verify format support and each mip on your own runtime. The device variant has build evidence only.
* **Separate build and runtime.** Finite, known WebAssembly modules can sometimes be translated ahead of time and exposed through a native interface. Check imports, numeric semantics, callbacks, memory growth, concurrent instances and licensing individually. A specialized adapter for known inputs cannot stand in for the full WebAssembly API.
* **Keep asynchronous work honest.** Signal completion of pipeline submission only after all submissions, then wait for actual completion before declaring the scene ready. Record compilation time separately. Parallel task durations overlap and cannot be summed into end-to-end startup time.
