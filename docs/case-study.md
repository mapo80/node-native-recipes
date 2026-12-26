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

[All iterations](../evidence/case-study/image-work.csv) include warm-ups. Each system ran eight processes in order **A B B A B A A B**, with A as the reference. Each process ran nine iterations. Discard iteration 0, keep 32 observations per variant and use the mean of the two middle values for the median. The p95 is the 31st of 32 ordered values. CPU is the user plus system delta of [`process.cpuUsage()`](https://nodejs.org/docs/v26.15.1/api/process.html#processcpuusagepreviousvalue). Elapsed time uses `performance.now()`. Input setup, initialization and output hashing are outside the timed interval. Each value was recorded to 0.01 ms.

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

## Lessons for a port

* **Check the first request.** Trace which image actually blocks the first screen before building an asset cache. Separate decode, resize, mask and compositing. A worker can hide main-thread stalls while leaving total CPU cost intact.
* **Preserve the output.** A first attempt at preprocessing compressed GPU textures matched simulation state but changed 20 of 23 sampled mip uploads. Using the same transcoding path at build time restored all 23. Compare output bytes, frame captures and deterministic state together.
* **Target the GPU format.** The experiment prepared 18 textures with 205 mip levels, using ETC2 for the simulator and ASTC for the intended device path. Verify format support and each mip on your own runtime. The device variant has build evidence only.
* **Separate build and runtime.** Finite, known WebAssembly modules can sometimes be translated ahead of time and exposed through a native interface. Check imports, numeric semantics, callbacks, memory growth, concurrent instances and licensing individually. A specialized adapter for known inputs cannot stand in for the full WebAssembly API.
* **Keep asynchronous work honest.** Signal completion of pipeline submission only after all submissions, then wait for actual completion before declaring the scene ready. Record compilation time separately. Parallel task durations overlap and cannot be summed into end-to-end startup time.
