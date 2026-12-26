# Worker benchmark · observed wall time

Each batch scans 131,072 unsigned 16-bit integers 32 times. The worker discards 4 warm-up rounds and records 32 rounds per implementation. Lower times are better.

| Host | Implementation | Median (ms) | p95 (ms) | Maximum (ms) |
|---|---|---:|---:|---:|
| macOS | JavaScript | 3.294 | 10.595 | 32.794 |
| macOS | C via Node-API | 0.614 | 1.778 | 3.620 |
| Android emulator | JavaScript | 3.531 | 8.126 | 12.249 |
| Android emulator | C via Node-API | 0.625 | 2.117 | 3.548 |
| iOS Simulator | JavaScript | 166.248 | 317.489 | 323.877 |
| iOS Simulator | C via Node-API | 0.645 | 1.798 | 2.772 |
| Chromium | JavaScript | 3.300 | 4.300 | 6.200 |
| Firefox | JavaScript | 3.000 | 4.000 | 6.000 |
| WebKit | JavaScript | 2.500 | 4.000 | 4.000 |

## Paired observations

The ratio is the median of JS time divided by C time **in each round**. Values above 1 favor C. The last column counts strict wins for C.

| Host | Median paired ratio | C faster in |
|---|---:|---:|
| macOS | 5.28× | 32/32 |
| Android emulator | 5.45× | 32/32 |
| iOS Simulator | 192.12× | 32/32 |

```mermaid
xychart-beta
    title "Median JS time per batch"
    x-axis ["macOS", "Android emulator", "iOS Simulator", "Chromium", "Firefox", "WebKit"]
    y-axis "Milliseconds" 0 --> 191.2
    bar [3.294, 3.531, 166.248, 3.300, 3.000, 2.500]
```

```mermaid
xychart-beta
    title "Browser workers · median JS time per batch"
    x-axis ["Chromium", "Firefox", "WebKit"]
    y-axis "Milliseconds" 0 --> 3.8
    bar [3.300, 3.000, 2.500]
```

```mermaid
xychart-beta
    title "Median C time per batch including Node-API calls"
    x-axis ["macOS", "Android emulator", "iOS Simulator"]
    y-axis "Milliseconds" 0 --> 0.8
    bar [0.614, 0.625, 0.645]
```

The charts use separate vertical scales. Values include the per-call boundary checks and exclude startup, loading, message transfer, UI work and disk I/O. The phones were virtual devices. Do not rank physical devices from these results.

## Raw records

* [macOS](../evidence/mac/result.json)
* [Android emulator](../evidence/android/result.json)
* [iOS Simulator](../evidence/ios-simulator/result.json)
* [Chromium](../evidence/browser/chromium.json)
* [Firefox](../evidence/browser/firefox.json)
* [WebKit](../evidence/browser/webkit.json)

## Repeat run

New processes, new virtual devices, same workload. This second session used a separate working directory on the same Mac. Each cell reports a median in ms. The raw links include all 32 rounds. A dash means a native add-on does not run in that environment.

| Host | JS run 1 | JS run 2 | C run 1 | C run 2 | Second-run paired ratio |
|---|---:|---:|---:|---:|---:|
| [macOS](../evidence/repeat/mac/result.json) | 3.294 | 3.297 | 0.614 | 0.614 | 5.38× |
| [Android emulator](../evidence/repeat/android/result.json) | 3.531 | 16.437 | 0.625 | 0.617 | 26.79× |
| [iOS Simulator](../evidence/repeat/ios-simulator/result.json) | 166.248 | 177.226 | 0.645 | 0.622 | 236.14× |
| [Chromium](../evidence/repeat/browser/chromium.json) | 3.300 | 3.950 | — | — | — |
| [Firefox](../evidence/repeat/browser/firefox.json) | 3.000 | 3.000 | — | — | — |
| [WebKit](../evidence/repeat/browser/webkit.json) | 2.500 | 3.000 | — | — | — |

To inspect the second run alone, use `node test/report.mjs evidence/repeat` from the repository root.

[Protocol and limitations](../RESULTS.md) · [Benchmark source](../example/shared/benchmark.mjs) · [Table generator](../test/report.mjs)
