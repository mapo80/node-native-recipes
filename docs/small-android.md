# A smaller Node.js for Android · 79 MB to 32 MB at the same pace

[Overview](../README.md) · [Node.js boundaries](node.md) · [Mobile](mobile.md) · [Attribution](../NOTICE.md)

An app that embeds Node.js carries a whole runtime, and most of it is never called. This target builds `libnode.so` for apps that start Node once and talk to it through [Node-API](https://nodejs.org/docs/v26.15.1/api/n-api.html).

| `libnode.so`, Node.js 26.15.1, arm64, stripped | Bytes |
|---|---:|
| `./build.sh android`, with `libc++_shared.so` beside it | 79,154,728 |
| `./build.sh android-small`, C++ library included | **32,162,616** |

## Get it

* **Ready made:** [the release](https://github.com/mapo80/node-native-recipes/releases/tag/node-26.15.1-android-arm64-small) has the library, its licenses and its digests. Android 10 or later, arm64-v8a, 16 KB memory pages.
* **Build it:** `./build.sh android-small`, with Docker and Node.js 26.15.1. The result is `out/android-small/libnode.so`. A Linux machine prepared by the lines of [the Dockerfile](../runtime/android/Dockerfile) needs no Docker.

The host calls `node::Start(int, char**)` as in [the example](../example/embed.h). Link with it or look the name `_ZN4node5StartEiPPc` up with `dlsym`.

## What it cannot do

Check your dependencies before you change over. Beyond [the options removed from every target](../runtime/without.txt):

| Gone | What happens |
|---|---|
| Any V8, libuv or Node C++ name except `node::Start` | Your library does not link or load. Add the name to [exports.map](../runtime/small/exports.map) and build again |
| `Intl.Collator`, `localeCompare` by language, transliteration | No data for them. Do not call them |
| `style: 'unit'` in `Intl.NumberFormat` | No unit names |
| Writing brotli or zstd | `zlib` reports `ERR_ZLIB_INITIALIZATION_FAILED`. Reading both works. Deflate and gzip are unchanged |
| Locales other than root, English and Italian | As in every target here. Change [without.txt](../runtime/without.txt) |

## Where the bytes went

| Step | `libnode.so` after it |
|---|---:|
| Start | 79.15 MB |
| **Hide every name but the entry point and Node-API.** A visible name keeps all it reaches, so only now can `--gc-sections` drop what nobody calls. Identical code once (`--icf=safe`), no unwind tables, packed relocations | 46.76 MB |
| Node's own JavaScript without comments (7.4 to 4.5 MB), ICU without two kinds of data, `-Oz` or `-Os` for code whose speed is not felt: OpenSSL's protocol code, ICU, most of `src/` | 40.08 MB |
| V8's optimizing compilers at `-Os`. They work on threads of their own | 37.85 MB |
| Node's own JavaScript in one zstd frame, 4.5 MB in 0.8, opened when the library loads. libc++ inside | 34.78 MB |
| ICU's data compressed. No brotli or zstd encoder. This is the library in the release | **32.16 MB** |
| V8's debugger, profiler, logging, start-up, snapshot, big integer and date code at `-Os`. This is what `./build.sh android-small` makes | **32.11 MB** |

[Exact bytes](../evidence/small-android/libnode-steps.csv). [cc.sh](../runtime/small/cc.sh) lists which code gets which setting. V8's runtime, the calls between JavaScript and add-ons, libuv, zlib and the ciphers of a connection stay at full speed.

## Did it get slower?

We asked a separate application on a tablet with a Snapdragon 8 Gen 1 and Android 16: a 3D app with one busy JavaScript thread. Two packages of it, by turns, eight whole sessions of 77 seconds, 23.7 to 24.4 °C, timed by the screen itself with `dumpsys SurfaceFlinger --latency`.

| | Before | Small |
|---|---|---|
| Pictures a second, each session | 61.6, 61.6, 61.3, 61.7 | 61.0, 61.8, 61.5, 61.7 |
| 95th percentile between two pictures | 16.7 ms in each | 16.7 ms in each |
| Over 20 ms, of about 4,500 | 29, 61, 32, 40 | 164, 20, 24, 43 |
| First start after installing, to the title, mean of 4 | 1.78 s | 1.59 s |

Its deterministic state after 600 steps and two pictures were the same to the byte. [Sessions](../evidence/small-android/sessions.csv) · [First starts](../evidence/small-android/first-starts.csv).

**On a standalone headset** (Quest 2, 72 pictures a second at most), sessions of 60 seconds: 71.4, 71.2, 70.9 before and 71.5, 71.8, 71.5 with the small library in one scene, 71.9 and 71.8 in another.

**Read these with care.** One small session had 164 late pictures and the other three did not. We cannot explain it. The packages differed in more than Node, as the next section says, so the faster start is not Node's alone. This tablet had time to spare. On a device that is at its limit, measure `SMALL_LEVEL=1` too: it keeps V8's compilers at `-O3` for about 2.2 MB more.

## The rest of the package

The same application went from 146.0 to 82.2 MB as an APK. What helped besides Node:

* **The same linker flags for your own libraries.** `-Wl,--exclude-libs,ALL -Wl,--gc-sections -Wl,--icf=safe -Wl,--pack-dyn-relocs=android+relr -Wl,--use-android-relr-tags`. The last one matters: Android 10 does not read the standard RELR tags, only its own.
* **A stub for `__cxa_demangle`.** A static libc++ brings a name printer that only writes a nicer message when the program is already ending.
* **Read assets from the APK.** Unpacking them at the first start keeps every file on the device twice. Only what Node loads by itself, scripts and JSON, has to be a file: 5 MB instead of 33.
* **Look for files that are in twice**, under two hashed names. A bundler makes them when a style sheet and a script ask for the same picture.
* **Put like beside like before compressing.** Lists of numbers written column by column, and mesh indices as differences, press much better with brotli. Let the build open each one again and compare.

Compressing pictures again without loss gave nothing. Neither did leaving out OpenSSL's rarer ciphers, 0.2 MB for a poorer network.

## How to know that nothing broke

1. **Ask both libraries the same questions.** Hashes, TLS, `fetch`, workers, WebAssembly, dates in your languages, every built-in module loaded once. Compare the answers as text.
2. **Do it with Android's own loader.** `qemu-aarch64` with the `linker64` and `bionic` of an Android 10 system image runs on any Linux and finds a library that does not load. It says nothing about speed.
3. **Open things the way the app does.** We had removed a table from an audio library that nobody used. Our check rendered sound offline and passed. The app opened a live audio context, which loads that table at once, and ended. Only the tablet showed it.
4. **Run whole sessions on a device, by turns**, and look at a picture of each.

## Status

**A build from nothing works.** On 29 December 2026 `./build.sh android-small` ran from the sources to the checked library on Linux x86-64 with 5 processors of a shared server, in 6 hours 33 minutes.

**It is not the library in the release, byte for byte.** It is 49,152 bytes smaller. We had built the released one in steps, in one tree. Between two steps we added V8's debugger, profiler, logging, start-up, snapshot, big integer and date code to the list in `cc.sh`. Ninja compares command lines, and ours still named the same `cc.sh`, so it kept the old objects at `-O3`. Everything else has the same settings.

| | In the release | Built by this recipe |
|---|---|---|
| Size | 32,162,616 bytes | 32,113,464 bytes |
| Those parts of V8 | `-O3` | `-Os` |
| Ran on devices | The tablet above and the headset below | None |
| Android 10's own loader and C library, under qemu | Same answers from both | Same answers from both |

A second build in another folder, with every object made again by the current `cc.sh`, has the same 6,408,657 instructions as the recipe's, addresses aside. The path of the build folder is inside the library, so two folders never give the same checksum.

**If you wrap a compiler, put the wrapper's version in its name.** Otherwise an edited wrapper changes nothing until the objects are deleted. This recipe starts from an empty tree each time.

The small library has not run with [the counter example](../example/android.sh), which uses the `android` target.
