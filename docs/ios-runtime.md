# iOS runtime settings · measured on a physical phone

[Overview](../README.md) · [Mobile](mobile.md) · [Node.js internals](node.md) · [Compile TypeScript](compile.md)

Two settings made a larger difference on a real iPhone than most code changes. We found both in a separate application, a program with a 3D scene, simulation and sound, built on the [JIT-less Node.js runtime](mobile.md#ios) of this repository. The device is an iPhone X from 2017 with iOS 16.7 and an A11 processor: two fast cores and four slow ones. Neither problem showed in the Simulator.

## Give V8 a normal young generation

The iOS build uses `--v8-lite-mode`. In Node.js 26.15.1 that mode also implies `max_semi_space_size=1`, so new objects get a space of 1 MiB per half. A program that makes a few megabytes of short-lived objects every second then collects all the time.

Setting the size alone does nothing, because the implied value replaces it. Turn off the mode's defaults and set both sizes when you start Node.js:

```text
node --no-lite-mode --max-semi-space-size=16 --min-semi-space-size=16 main.mjs
```

You can see the effect with an ordinary Node.js 26.15.1 on a desktop. This prints the size of the new space in bytes, after some work, for the four combinations:

```sh
code='let x=[];for(let i=0;i<3e6;i++)x[i%1000]={i};console.log(require("v8").getHeapSpaceStatistics().find((s)=>s.space_name==="new_space").space_size)'
sizes='--max-semi-space-size=16 --min-semi-space-size=16'
node --jitless -e "$code"                                       # 4194304
node --jitless --lite-mode -e "$code"                           # 2097152
node --jitless --lite-mode $sizes -e "$code"                    # 2097152, the sizes are ignored
node --jitless --lite-mode --no-lite-mode $sizes -e "$code"     # 33554432
```

In an embedded host, put the same words before the script in the arguments of `node::Start`. The build still has no JIT: that comes from `--jitless`, which is set separately. Keep that word in the arguments. On a desktop Node.js, which has a JIT, `--lite-mode --no-lite-mode` without `--jitless` brings WebAssembly back.

| Order | Setting | New space | Collections in 40 s | Collection | Main thread busy | Time to an interactive scene | Peak memory |
|---|---|---:|---:|---:|---:|---:|---:|
| 1 | Default in lite mode | 2 MiB | 5,799 | 38.7 ms/s | 824 ms/s | 14.8 s | 277 MB |
| 2 | 16 MiB per half | 32 MiB | 400 | 7.0 ms/s | 715 ms/s | 10.4 s | 369 MB |
| 3 | Default in lite mode | 2 MiB | 5,739 | 38.2 ms/s | 809 ms/s | 15.6 s | 279 MB |

[Raw values](../evidence/ios-runtime/young-generation.csv). One session per row, on a phone at 41 °C.

Read the table with care. The drop in collections is large and repeats. The rest of the gain has more than one possible cause: `--no-lite-mode` changes other defaults of V8 as well, and in row 2 a background worker ran at a higher priority class. Collection itself accounts for about a third of the time saved. Measure your own program with and without all three words.

The same program on a desktop, with `--jitless` in every row, separates the space from the other defaults of lite mode:

| Setting | Collections |
|---|---:|
| Lite mode | 4,043 |
| Lite mode, maximum 16 | 4,043 |
| Lite mode, both sizes 16 | 3,786 |
| No lite mode, both sizes 1 | 3,786 |
| No lite mode, both sizes 16 | 230 |

So the number of collections follows the size of the space, and lite mode has to go for the size to be accepted. Each collection takes longer in the larger space: about 0.7 ms instead of 0.27 ms on the phone.

* **It costs memory.** Here about 90 MB at the peak. Try 4 and 8 MiB and keep the smallest that works for you.
* **Check that it took effect.** `v8.getHeapSpaceStatistics()` reports the size of `new_space`.
* **Worker threads have their own heap.** Set `resourceLimits.maxYoungGenerationSizeMb` where a worker allocates much. We have not measured that.

## Keep a busy worker off the real-time class

An audio library may ask for real-time priority for the thread that fills its buffers. That is right for a short callback. If the thread runs a JavaScript synthesizer that needs a whole core, it can hold one of the phone's two fast cores. In our samples the worker was on a fast core nearly all the time, and the main thread, although it has the class for user interaction, was on a slow core half of the time.

| | Synthesizer in JavaScript | No synthesizer |
|---|---:|---:|
| Frames per second | 13.0 | 24.1 |
| Main thread found on a fast core | 198 of 401 samples | 527 of 530 samples |
| Main thread busy | 975 ms/s | 695 ms/s |
| Audio worker busy | 984 ms/s | 0 |
| Time to an interactive scene | 19.7 s | 14.0 s |

[Raw values](../evidence/ios-runtime/audio-thread.csv). One session each. Taking the synthesizer away removes its load as well as its priority, so this table does not say which of the two did the harm. We have not run the same worker at normal priority.

The remedy was to make the work small, not to lower its priority: [the synthesizer compiled ahead of time](compile.md#in-a-whole-application) runs inside the audio callback and leaves the fast core free.

## How to look

* Read the processor time of your own threads with `thread_info` and `THREAD_BASIC_INFO`, not only the clock.
* Read the core a thread runs on now and then, and count. A thread that is busy for 97% of the time may simply sit on the wrong core.
* A hot phone lowers its clock. Compare two versions by turns within one session where you can. Two sessions at different temperatures can differ more than the change you test.
* Judge the picture by a screenshot of the device. A program that draws into its own texture can report correct frames while the screen stays black.
