# Node.js · runtime, host and add-on boundaries

[Overview](../README.md) · [Results](../RESULTS.md) · [Desktop](desktop.md) · [Browser](browser.md) · [Mobile](mobile.md) · [Attribution](../NOTICE.md)

## Three interfaces, three different commitments

| Interface | Used here | What you own |
|---|---|---|
| JavaScript modules | [Shared worker](../example/shared/worker.mjs) and [fixture](../example/shared/measure.mjs) | Keep the common computation independent of DOM, filesystem and host services. Expose host functions only where needed. |
| C++ embedding | [Mobile entry](../example/embed.h) calls `node::Start(int, char**)` | Link against the exact runtime you built. Recheck exported symbols whenever changing Node, flags, platform or compiler. |
| C Node-API | [Counter](../example/count.c) and [image add-on](image.md), API level 8 | Use only the selected C API surface. Build a binary for each OS, CPU and SDK. Test initialization in both main and worker environments. |

Read [the Node.js embedder guide](https://nodejs.org/docs/v26.15.1/api/embedding.html), [the pinned C++ declarations](https://github.com/nodejs/node/blob/v26.15.1/src/node.h) and [Node-API ABI stability](https://nodejs.org/docs/v26.15.1/api/n-api.html). The ABI promise of Node-API applies to that API. It does not cover the host C++ entry, direct V8 or libuv use, external dependencies or cross-OS binary compatibility.

The two mobile hosts allocate contiguous writable argument storage, append a null pointer and hold that storage until Node returns. A host thread runs Node's event loop once. [The Node entry module](../example/shared/main.mjs) loads one bundled module via [`process.dlopen`](https://nodejs.org/docs/v26.15.1/api/process.html#processdlopenmodule-filename-flags) and starts a [worker thread](https://nodejs.org/docs/v26.15.1/api/worker_threads.html). The only library path comes from host code. The add-on asks Node-API for the typed-array pointer and length. It never keeps the pointer after the call. A byte offset, a zero-length view and an invalid type each have a check.

## Follow one build

```mermaid
flowchart TD
    V["Node version, recipe, options and patches"] --> K["Compute recipe key"]
    K --> Q{"Manifest, files and mode valid?"}
    Q -->|Yes| R["Return cached runtime"]
    Q -->|No| L["Acquire build lock"]
    L --> F["Fetch and verify source SHA-256"]
    F --> P["Unpack and apply target patches with zero fuzz"]
    P --> M["macOS · configure and make"]
    P --> A["Android · Docker and Ninja"]
    P --> I["iOS · configure, make and framework link"]
    M --> T["Stage outputs and license"]
    A --> T
    I --> T
    T --> U["Check hashes and executable mode"]
    U --> O["Promote to out/target"]
```

`.node-version` pins **26.15.1**. See the [release archive](https://nodejs.org/download/release/v26.15.1/), [published SHA-256 list](https://nodejs.org/download/release/v26.15.1/SHASUMS256.txt), [source tree](https://github.com/nodejs/node/tree/v26.15.1) and [configure implementation](https://github.com/nodejs/node/blob/v26.15.1/configure.py). The source tarball hash in [versions.sh](../runtime/versions.sh) is `d8c56403ffefb6540335541eb03261a3bb107ada6f4f5798b39890f35556e1f7`. The sample fetches [node-api-headers 1.9.0](https://registry.npmjs.org/node-api-headers/1.9.0) with a separate digest.

### What changes in this Node build

The exact common flags are in [without.txt](../runtime/without.txt). Audit the full dependency graph before adopting them.

| Option or group | Effect on a consumer | Action before porting |
|---|---|---|
| `--with-intl=small-icu`, `--with-icu-locales=root,en,it` | Restricted ICU data | Test the locales your application formats and sorts. |
| `--without-npm`, `--without-amaro` | No packaged npm or built-in TypeScript stripping | Bundle JavaScript, modules, workers and data ahead of time. |
| `--without-inspector`, `--v8-disable-object-print` | Fewer debugging facilities | Use a separate diagnostic build and remeasure production builds. |
| `--without-sqlite`, `--without-ffi`, `--without-lief` | Native features some dependencies expect are removed | Exercise storage, FFI and executable packaging explicitly. |
| `--v8-disable-temporal-support` | Temporal support disabled | Audit date and time handling. |
| [Android-specific flags](../runtime/android.sh) | Shared library, cross-build for arm64, OpenSSL assembly disabled | Package the matching C++ runtime. Test on the oldest supported API level. |
| [Small Android target](small-android.md) | One 32 MB library with only `node::Start` and Node-API visible, no collation, no brotli or zstd encoder | Read what it cannot do. Measure on your device. |
| [iOS-specific flags](../runtime/ios.sh) | JIT-less V8 lite mode, no Maglev or TurboFan, no startup snapshot, Node code cache or single-executable support | Check startup costs and dependencies on native WebAssembly. [Give V8 a normal young generation](ios-runtime.md#give-v8-a-normal-young-generation). |

The browser uses none of these switches. This is a downstream recipe. Consult upstream [platform support](https://github.com/nodejs/node/blob/v26.15.1/BUILDING.md) for the distinction between an official Node target and a downstream port.

## Cache and failure tests

```sh
./test/cache.sh
./test/patches.sh
node test/check.mjs
node test/timing.mjs
```

The cache check creates throwaway outputs for each target without a Git repository. It changes the options, modifies a patch where applicable, removes or changes an artifact and removes executable permission. A stale completion marker cannot satisfy [the validator](../runtime/cache.sh). The patch check extracts the touched files from the verified release and applies two independent patch series. These fast tests cover specific failure modes. A successful compiler run and a working consumer require the platform commands too.

The cache key includes the target, version, selected scripts, patches and Android Dockerfile. The manifest checks expected output contents and the runtime executable mode. It is a local consistency test. It excludes the installed SDK, host compiler, environment flags, network changes and resolved Docker base image. A party able to replace files and manifests can also replace those checks. Use a fresh checkout for a toolchain change. Never mix platform outputs in the same folder.

## Diagnosis

| Observation | Check first |
|---|---|
| An archive build fails outside Git | Ensure the root contains `.node-version` and executable scripts. Run `./test/cache.sh`. |
| A build stops with a lock | Confirm no process is building in this checkout. Only then remove an empty stale lock with `rmdir .build/build.lock`. |
| A patch no longer applies | Verify the tarball digest and release version. Rebase the patch against that source and run `./test/patches.sh` again. |
| Node starts but a package throws on import | Inspect unconditional imports, optional Node features, dynamic loading, WebAssembly and browser-only APIs. |
| App cannot load a native extension | Check CPU, SDK platform, exported symbols, loader paths, signing and C++ runtime. Inspect the final package. |
| App returns no result | Check the worker error or early exit, writable path, missing bundled modules and host thread stack. Inspect native logs before increasing a timeout. |
| A benchmark appears very fast | Verify the checks ran, inspect the raw times and repeat with the same input and host. Check timer precision. |

## Upgrading the runtime

1. Read the upstream release notes, supported toolchains and [Node.js release schedule](https://github.com/nodejs/Release). Pin a reviewed version and verify the source digest against the official release.
2. Update `.node-version` and `runtime/versions.sh`. Check each option against `configure.py`. Review patch authorship and notices. Keep Android SDK, NDK, API, compiler wrappers, manifest and sample in agreement.
3. Build from clean directories, record toolchain versions and save the generated artifact manifests. Compare symbols, platform targets and package alignment.
4. Run the consumer on every target, regenerate the performance tables, and repeat lifecycle and package tests on physical devices before shipping.
