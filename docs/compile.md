# Compile TypeScript ahead of time · native code without a JIT

[Overview](../README.md) · [Results](../RESULTS.md) · [Mobile](mobile.md) · [Image add-on](image.md) · [Example](../example/compile/synth.ts)

An iOS app cannot generate machine code while it runs, so the Node.js build in this repository [runs V8 without a JIT](node.md). Numeric JavaScript then costs tens of times more processor time. Rewriting that code in C++ is one answer, and [the image add-on](image.md) shows it. This recipe shows another: **keep the TypeScript, and compile it to a native library on the build machine.** The browser and the desktop keep running the same source as JavaScript.

The compiler is [scriptc](https://github.com/vercel-labs/scriptc) from Vercel Labs, under the Apache License 2.0. It is experimental and accepts a subset of TypeScript. This recipe pins version 0.6.0.

```mermaid
flowchart LR
    TS["synth.ts · one source"] --> Web["Browser AudioWorklet<br/>or Node.js with a JIT"]
    TS --> Lib["library.ts · five exported calls"]
    Lib --> C["scriptc on the build machine"]
    C --> Mac["macOS archive"]
    C --> IOS["iOS archives"]
    C --> Android["Android archive"]
    Mac --> Host["C host · audio thread"]
    IOS --> Host
    Android --> Host
```

## When it fits

| Good candidate | Poor candidate |
|---|---|
| Numeric loops over typed arrays: audio, geometry, codecs, simulation | Code that spends its time in Node.js or browser APIs |
| Fixed memory, made before the work starts | Code built on `any`, proxies or modules loaded at run time |
| A few calls with plain numbers at the boundary | Asynchronous exports. Library mode supports no promises or timers |
| A target without a JIT | A desktop process where V8 already compiles the loop. See the table below |

## Run it

You need macOS on Apple silicon, Xcode with its command line tools and Node.js 26.15.1. Android also needs [NDK](https://developer.android.com/ndk/downloads) r29 and [zig](https://ziglang.org/download/), which the compiler uses for that target. We used zig 0.16.0.

```sh
./example/compile/build.sh mac
node --test test/compile.test.mjs
node test/compile-bench.mjs

./example/compile/build.sh ios-simulator
./test/compile-simulator.sh

./example/compile/build.sh ios
./example/compile/build.sh android
```

The first build runs `npm ci --ignore-scripts` in `example/compile`. The compiler and its packs for the targets take about 570 MB there. An app needs none of it at run time.

| Target | Status |
|---|---|
| macOS arm64 | Built and run. Same samples as Node.js |
| iOS Simulator arm64 | Built and run in an iPhone 17 Simulator with iOS 26.2. Same samples as Node.js on the Mac |
| iOS device arm64 | Linked only |
| Android arm64-v8a | Built and run on a tablet with Android 10, from the adb shell without an app. Same samples as Node.js on the Mac |

## How the example is built

| File | Role |
|---|---|
| [synth.ts](../example/compile/synth.ts) | Sixteen voices and an echo. It allocates in its constructors and nothing while it renders |
| [library.ts](../example/compile/library.ts) | The calls a host may make |
| [library.json](../example/compile/library.json) | Their C names and types, read by `scriptc build --lib` |
| [host.c](../example/compile/host.c) | Calls the library from a thread of its own, as an audio callback would |
| [play.ts](../example/compile/play.ts), [score.ts](../example/compile/score.ts) | The same work in Node.js, on the same input |
| [build.sh](../example/compile/build.sh) | Coverage check, archive and link for one target |

1. **Check coverage first.** `scriptc coverage library.ts --fail-on blockers` lists every construct that does not compile, with its line. The build script stops there. It takes seconds and tells you whether to go on.
2. **Export a few plain calls.** Numbers go in as `f64`. For arrays, the library returns the address of memory it owns. The host writes commands into `inbox` and reads samples from `block`, so no call passes a buffer.
3. **Choose one thread.** The host makes every call, starting with `synth_init`, from its audio thread. Create the synthesizer before the sound starts, because that step allocates.
4. **Keep the reference.** Run the same input through Node.js and compare the raw bytes. Listening does not find a wrong last digit, or a constant that is slightly off.

### Changes a larger program needed

We also compiled the synthesizer of a separate application, several thousand lines of TypeScript. The first coverage report accepted 3,327 of 3,333 statements. A handful of changed lines cleared the rest and one allocation. None of them touched the arithmetic:

* `ArrayLike<number>` became `Float32Array`. The interface has no compiled form.
* An object checked with `satisfies` got an explicit `Record` type, so that its members share one layout.
* A helper took a boolean instead of an object of several possible types. The first form allocated a small object for each sounding voice in every block.

### Look for hidden allocation

A read such as `data[i] as number` gives a number or nothing in the compiler's eyes, and in library mode the 0.6.0 compiler can allocate a small box for that answer. Written as `data[i]!` the same read is a plain load. JavaScript does the same thing for both, so the web build does not change. Only a type checker and a compiler can tell them apart.

The compiler leaves its LLVM text beside the archive. [compile-boxes.mjs](../test/compile-boxes.mjs) follows the calls from the functions you name and fails if one of them can box a number. The build runs it for the two calls of the audio thread. This is what it said about an earlier version of `Synth.command`, and what it says now:

```text
Synth_command can box: Synth_command > bytes_idxOr > scr_union_new_f64
Synth_command never boxes a number
```

The check covers boxed numbers. Other allocations, such as a new array or object, need their own look.

## What we measured

Milliseconds of processor time to make one second of sound: median, with the least and the most. Lower is better.

| Where | Node.js without a JIT | Node.js with a JIT | Compiled | Runs of each |
|---|---:|---:|---:|---:|
| Apple M2 Pro | 161.1 (157.7 to 168.1) | 6.2 (6.1 to 6.5) | 6.3 (6.3 to 7.0) | 8 |
| Android tablet, fast cores | 989.8 (987.8 to 991.1) | 23.1 (23.1 to 23.1) | 21.6 (21.6 to 21.6) | 4 |
| Android tablet, slow cores | not run | 55.2 (54.8 to 55.5) | 54.3 (54.2 to 54.3) | 2 and 3 |

Raw samples: [Mac](../evidence/compile/macos-arm64/samples.csv), [tablet](../evidence/compile/android-tablet/samples.csv) · Environment: [Mac](../evidence/compile/macos-arm64/environment.json), [tablet](../evidence/compile/android-tablet/environment.json) · [Runner](../test/compile-bench.mjs)

* **Without a JIT** the compiled library needs 25 times less processor on the Mac and 46 times less on the tablet. There one core cannot do anything else in real time: 990 of every 1,000 ms go to this small synthesizer.
* **With a JIT** the two are equal within a few percent.

Each run is a fresh process that plays 20 s of sound once to warm up and once for the figure. The order is A B C C B A, four times on the Mac and twice on the tablet's fast cores. The timed part includes the commands and excludes startup, file access and hashing. All three ways gave the same 1,920,000 samples, byte for byte.

### In a whole application

**The separate application** showed the same pattern on the same Mac: 668.9 ms in Node.js without a JIT, 26.9 with it, 19.2 and 19.1 compiled. These are single runs over 10 s of a recorded session. Over 90 s, eight of its ten output channels were identical. The other two differed in 30 of 33,750 blocks, by at most 7.5e-9 with samples between −1 and 1. We have not traced that difference. The compiled code gave the same bytes on the Mac, in the iOS Simulator and on the tablet. There it took 94.3 ms on the fast cores, against 110.9 in Node.js with a JIT, and 252.8 against 324.9 on the slow ones (five runs each).

It then replaced its JavaScript `AudioWorklet` with the compiled library in its iOS app and played the same session on a **physical iPhone X** (2017, iOS 16.7). Everything else stayed the same. The rows are in the order they ran.

| Session | Frames per second | Frame interval p95 | Simulation speed | Audio past its deadline | Processor, percent of one core |
|---|---:|---:|---:|---:|---:|
| JavaScript | 16.6 | 95.0 ms | 88% | 54.6 of 96.4 s | 221 |
| Compiled | 27.5 | 50.2 ms | 100% | 0 of 89.2 s | 129 |
| Compiled | 28.2 | 50.2 ms | 100% | 0 of 89.1 s | 125 |
| JavaScript | 14.7 | 89.5 ms | 92% | 60.2 of 97.0 s | 221 |

The audio engine alone had kept one of the phone's two fast cores busy. "Past its deadline" sums the time by which audio callbacks overran their buffer. [Raw values](../evidence/compile/iphone-x-application/sessions.csv)

**The same method for decision code.** The application steers eight simulated opponents with about 15,000 statements of TypeScript. 96% compiled at once and about ten causes covered the rest. On a Mac the compiled version made the same 462,600 decisions bit for bit over 57,825 steps. One step took 26 to 40 µs, against 0.9 to 1.6 ms in Node.js without a JIT and 23 to 38 µs with it. This part has not been measured on a phone yet.

## Limits

* **The example itself has not run on a physical iPhone.** The simulator uses the Mac's processor. The figures without a JIT come from processes started with `--jitless` on a Mac and on an Android tablet.
* **With a JIT there is little to win in the loop itself.** The decision code above was 5 to 15% slower compiled than in V8 on the Mac. Reasons to compile there are a thread without JavaScript and steadier memory. Measure your own case.
* **The compiler is young.** Its public repository was created in July 2026. Pin the exact version, keep the lock file and keep the JavaScript path working, so that you can go back.
* **Floating point needs a test.** In [math.ts](../example/compile/math.ts) ten functions of `Math` gave the same bits in Node.js and in the compiled program on the Mac. The application above shows that a larger program can still differ. Compare on every target.
* **Read the clock with care.** On a busy machine the longest block by the wall clock measures the scheduler. The host reports processor time of its own thread.

## Alternatives we looked at

| Approach | Why it was not used here |
|---|---|
| C++ or Rust core, also compiled to WebAssembly for the web | Fast, and a rewrite. The right choice when the code does not exist yet, or when you want SIMD |
| [AssemblyScript](https://www.assemblyscript.org/) with [wasm2c](https://github.com/WebAssembly/wabt/tree/main/wasm2c) | A separate language with a familiar syntax, so the source must be converted |
| [Static Hermes](https://github.com/facebook/hermes) | Compiles JavaScript ahead of time inside its own runtime, which must then be embedded beside Node.js |
| A hidden web view | Has a JIT, and adds a second environment with its own audio lifecycle |
