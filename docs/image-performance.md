# Image add-on benchmark · observed times

Eight fresh processes per run in the order A B B A B A A B. A is [the JavaScript implementation](../example/image/reference.mjs), B is [the C++ core](../example/image/core/image.cpp) called through Node-API. Each process runs every case 12 times. The first 4 are warm-up and stay in the CSV. The tables use the other 8, which gives 32 samples per implementation.

One sample times a batch of calls. The tables divide by the batch size. Premultiply 1280 × 800: 8 calls; Downscale 1280 × 800 to 480 × 300: 4 calls; Coverage 1200 × 700, 1,024 points: 4 calls; Premultiply 4 × 4: 100,000 calls. Ratios above 1 favor C++. Every sample of a case produced the same output digest in both implementations.

## linux-arm64-container

Linux container. Processor name not reported, 6 logical CPUs, 12 GiB, linux 6.8.0-117-generic arm64, Node.js v26.15.1. Recorded 2026-12-26. Built with c++ (Debian 12.2.0-14+deb12u1) 12.2.0. One-minute load 0 before and 0.08 after.

| Work per call | Implementation | Median elapsed | p95 elapsed | Maximum | Median CPU |
|---|---|---:|---:|---:|---:|
| Premultiply 1280 × 800 | JavaScript | 1.926 ms | 1.959 ms | 1.967 ms | 1.928 ms |
| Premultiply 1280 × 800 | C++ via Node-API | 1.031 ms | 1.117 ms | 1.170 ms | 1.033 ms |
| Downscale 1280 × 800 to 480 × 300 | JavaScript | 8.687 ms | 15.300 ms | 17.292 ms | 8.689 ms |
| Downscale 1280 × 800 to 480 × 300 | C++ via Node-API | 2.021 ms | 2.469 ms | 2.608 ms | 2.025 ms |
| Coverage 1200 × 700, 1,024 points | JavaScript | 3.125 ms | 4.709 ms | 5.079 ms | 3.712 ms |
| Coverage 1200 × 700, 1,024 points | C++ via Node-API | 1.985 ms | 2.195 ms | 2.239 ms | 1.986 ms |
| Premultiply 4 × 4 | JavaScript | 0.032 µs | 0.109 µs | 0.143 µs | 0.032 µs |
| Premultiply 4 × 4 | C++ via Node-API | 0.055 µs | 0.056 µs | 0.057 µs | 0.055 µs |

| Work per call | JavaScript median ÷ C++ median |
|---|---:|
| Premultiply 1280 × 800 | 1.87× |
| Downscale 1280 × 800 to 480 × 300 | 4.30× |
| Coverage 1200 × 700, 1,024 points | 1.57× |
| Premultiply 4 × 4 | 0.58× |

[Raw samples](../evidence/image/linux-arm64-container/samples.csv) · [Environment](../evidence/image/linux-arm64-container/environment.json)

## macos-arm64

Apple M2 Pro, 10 logical CPUs, 32 GiB, darwin 25.3.0 arm64, Node.js v26.15.1. Recorded 2026-12-26. Built with Apple clang version 17.0.0 (clang-1700.6.3.2). One-minute load 10.55 before and 10.02 after.

| Work per call | Implementation | Median elapsed | p95 elapsed | Maximum | Median CPU |
|---|---|---:|---:|---:|---:|
| Premultiply 1280 × 800 | JavaScript | 1.905 ms | 1.957 ms | 1.978 ms | 1.900 ms |
| Premultiply 1280 × 800 | C++ via Node-API | 1.040 ms | 1.070 ms | 1.081 ms | 1.035 ms |
| Downscale 1280 × 800 to 480 × 300 | JavaScript | 8.123 ms | 9.350 ms | 10.093 ms | 8.082 ms |
| Downscale 1280 × 800 to 480 × 300 | C++ via Node-API | 1.943 ms | 2.095 ms | 2.184 ms | 1.934 ms |
| Coverage 1200 × 700, 1,024 points | JavaScript | 2.182 ms | 2.744 ms | 3.451 ms | 2.452 ms |
| Coverage 1200 × 700, 1,024 points | C++ via Node-API | 1.909 ms | 1.959 ms | 1.978 ms | 1.902 ms |
| Premultiply 4 × 4 | JavaScript | 0.032 µs | 0.034 µs | 0.034 µs | 0.032 µs |
| Premultiply 4 × 4 | C++ via Node-API | 0.042 µs | 0.044 µs | 0.045 µs | 0.042 µs |

| Work per call | JavaScript median ÷ C++ median |
|---|---:|
| Premultiply 1280 × 800 | 1.83× |
| Downscale 1280 × 800 to 480 × 300 | 4.18× |
| Coverage 1200 × 700, 1,024 points | 1.14× |
| Premultiply 4 × 4 | 0.75× |

[Raw samples](../evidence/image/macos-arm64/samples.csv) · [Environment](../evidence/image/macos-arm64/environment.json)

## macos-arm64-repeat

Apple M2 Pro, 10 logical CPUs, 32 GiB, darwin 25.3.0 arm64, Node.js v26.15.1. Recorded 2026-12-26. Built with Apple clang version 17.0.0 (clang-1700.6.3.2). One-minute load 6.57 before and 6.28 after.

| Work per call | Implementation | Median elapsed | p95 elapsed | Maximum | Median CPU |
|---|---|---:|---:|---:|---:|
| Premultiply 1280 × 800 | JavaScript | 1.963 ms | 2.450 ms | 2.491 ms | 1.944 ms |
| Premultiply 1280 × 800 | C++ via Node-API | 1.066 ms | 2.173 ms | 2.304 ms | 1.061 ms |
| Downscale 1280 × 800 to 480 × 300 | JavaScript | 8.248 ms | 8.810 ms | 9.151 ms | 8.184 ms |
| Downscale 1280 × 800 to 480 × 300 | C++ via Node-API | 1.981 ms | 2.285 ms | 2.362 ms | 1.951 ms |
| Coverage 1200 × 700, 1,024 points | JavaScript | 2.197 ms | 2.556 ms | 2.866 ms | 2.447 ms |
| Coverage 1200 × 700, 1,024 points | C++ via Node-API | 1.917 ms | 2.048 ms | 2.184 ms | 1.902 ms |
| Premultiply 4 × 4 | JavaScript | 0.032 µs | 0.037 µs | 0.038 µs | 0.032 µs |
| Premultiply 4 × 4 | C++ via Node-API | 0.043 µs | 0.045 µs | 0.048 µs | 0.043 µs |

| Work per call | JavaScript median ÷ C++ median |
|---|---:|
| Premultiply 1280 × 800 | 1.84× |
| Downscale 1280 × 800 to 480 × 300 | 4.16× |
| Coverage 1200 × 700, 1,024 points | 1.15× |
| Premultiply 4 × 4 | 0.75× |

[Raw samples](../evidence/image/macos-arm64-repeat/samples.csv) · [Environment](../evidence/image/macos-arm64-repeat/environment.json)

Argument checks, result allocation and the Node-API call are inside the timed interval. Input creation, library loading, process startup and hashing are outside. The median is the mean of the two middle values and p95 is the nearest rank.

[Protocol and limitations](../RESULTS.md#5-image-add-on) · [How to build and measure](image.md) · [Runner](../test/image-bench.mjs) · [Report generator](../test/image-report.mjs)
