# Image add-on · one C++ source, one binary per target

[Overview](../README.md) · [Results](../RESULTS.md) · [Measured tables](image-performance.md) · [Desktop](desktop.md) · [Mobile](mobile.md) · [Node.js internals](node.md)

This example is a small image library with three operations. It has a C++17 core, a Node-API 8 binding and a JavaScript implementation that returns the same bytes. Use it as a starting point for an expensive calculation of your own.

| Operation | Input | Result |
|---|---|---|
| `premultiply(rgba)` | `Uint8Array`, four bytes per pixel | Changes the array in place and returns it |
| `downscale(rgba, width, height, targetWidth, targetHeight)` | Premultiplied pixels and whole sizes | A new `Uint8Array` with the exact area average |
| `coverage(points, width, height)` | `Float64Array` of x, y pairs forming one closed polygon | A new `Uint8Array` with one anti-aliased coverage byte per pixel |

`coverage` adds signed areas and clamps the sum. A simple polygon gives its exact area per pixel, rounded to a byte. Where a polygon crosses itself, parts running in opposite directions cancel each other out.

## Why one source and one binary per target

**One source.** Every platform runs the same algorithm, so one set of expected values covers all of them. A fix reaches every target with the next build.

**One binary per target.** Node-API keeps its ABI stable across Node.js versions. It does not make machine code portable. Each operating system has its own file format, loader and symbol rules, and each CPU has its own instructions. An iPhone and an iOS Simulator on Apple silicon are both arm64, yet they need different binaries.

```mermaid
flowchart TB
    App["Application code in JavaScript"] --> Choice{"Implementation chosen at build time"}
    Choice -->|"Browser, or no proven gain"| JS["reference.mjs · plain JavaScript"]
    Choice -->|"Native target with a proven gain"| Load["load.mjs · process.dlopen with an absolute path"]
    Load --> Bind["binding.cpp · types, sizes, limits, errors"]
    Bind --> Core["core/image.cpp · pixels and geometry only"]
    CMake["CMakeLists.txt · one source list"] --> Mac["macOS · image.node, Mach-O bundle"]
    CMake --> Win["Windows · image.node, PE DLL"]
    CMake --> Lin["Linux · image.node, ELF"]
    CMake --> Droid["Android · libimage.so, ELF"]
    CMake --> IOS["iOS · Image.framework per SDK"]
    Core -.-> CMake
    Bind -.-> CMake
```

| Part | Owns | Must not contain |
|---|---|---|
| [Core](../example/image/core/image.cpp) | The arithmetic. Plain pointers, sizes and `std::vector` scratch memory | Node.js handles, platform SDKs, file paths, application state |
| [Binding](../example/image/binding.cpp) | Argument checks, result allocation, C++ exceptions turned into JavaScript errors | Algorithms, global state |
| [JavaScript](../example/image/reference.mjs) | The readable definition of the result, and the browser path | Node.js imports |
| [Loader](../example/image/load.mjs) | One explicit library path and a clear failure | A silent fallback to a slower implementation |

## Build matrix

The host was an Apple silicon Mac. **Run** means that the complete [parity test](../test/image.test.mjs) loaded that binary in Node.js 26.15.1. **Linked only** means that the compiler and linker accepted it and [the layout check](../test/image-layout.sh) read it. Nothing has loaded it yet.

| Target | Command | Output in `out/image/` | Status |
|---|---|---|---|
| macOS arm64 | `./example/image/build.sh mac` | `mac/image.node` | Built, loaded and run |
| Linux arm64, container | `./example/image/build.sh linux-container` | `linux-container/image.node` | Built, loaded and run. Also run with address and undefined behaviour sanitizers |
| Linux, on a Linux machine | `./example/image/build.sh linux` | `linux/image.node` | Run inside that container. Not run on a separate Linux machine |
| Linux x64, cross-linked on arm64 | `./example/image/build.sh linux-x64-cross` | `linux-x64-cross/image.node` | Built, loaded and run under QEMU user emulation. Not run on an x64 CPU |
| Windows x64, mingw-w64 | `./example/image/build.sh windows-mingw` | `windows-mingw/image.node` | Linked only |
| Windows x64, MSVC | [Commands below](#windows) | Build folder | Recipe not run |
| Android arm64-v8a, API 29 | `./example/image/build.sh android` | `android/libimage.so` | Linked only |
| iOS device arm64, 16.4 | `./example/image/build.sh ios` | `ios/Image.framework` | Linked only |
| iOS Simulator arm64, 16.4 | `./example/image/build.sh ios-simulator` | `ios-simulator/Image.framework` | Linked only |

```sh
# From the repository root, for the machine you are on
./example/image/build.sh mac
node test/image.test.mjs out/image/mac/image.node

# Inspect every library you have built
export ANDROID_HOME="$HOME/Library/Android/sdk"
./test/image-layout.sh
```

You need CMake 3.24 or later, Ninja and the compiler for the target. A build takes seconds and always starts from an empty folder. Only the header archive is cached. `out/image/<target>/build.txt` records the toolchain, and `artifacts.sha256` lets the layout check notice a file that changed afterwards.

```mermaid
flowchart TD
    Pins["runtime/versions.sh · versions and SHA-256"] --> Get["CMake downloads node-api-headers and checks the digest"]
    Get --> Inc["C headers"]
    Get --> Def["List of Node-API names"]
    Src["core/image.cpp and binding.cpp"] --> Obj["Compile · C++17, hidden symbols, no fused multiply-add"]
    Inc --> Obj
    Def -->|Windows| Imp["Import library for node.exe"]
    Def -->|Android| So["Empty libnode.so to link against"]
    Def -->|iOS| Tbd["NodeMobile.tbd text stub"]
    Def -->|"macOS and Linux"| Late["Names stay undefined until loading"]
    Obj --> Link["Link one library"]
    Imp --> Link
    So --> Link
    Tbd --> Link
    Late --> Link
    Link --> Out["out/image/target with toolchain record and hashes"]
    Out --> Layout["image-layout.sh · format, CPU, imports, alignment, signature"]
    Out --> Parity["image.test.mjs · where this machine can load it"]
```

The stubs contain names only and are never shipped. They let you link an Android or iOS add-on without building Node.js first. At run time the names come from the application's own `libnode.so` or `NodeMobile.framework`.

### Linux

`linux-container` needs a Docker engine. It builds [a pinned Node.js and Debian 12 image](../example/image/linux/Dockerfile), copies the sources into a temporary container, builds, runs the tests and copies the library out. On a Linux machine with CMake, Ninja, a C++ compiler and `shasum`, use `linux`.

The library carries the C++ runtime inside, so it depends only on the C library. The container build needs **glibc 2.36**. Build in an older distribution if your users have an older one.

```sh
./example/image/build.sh linux-container
./test/image-linux-more.sh sanitize
# On an arm64 host only
./example/image/build.sh linux-x64-cross
./test/image-linux-more.sh x64
```

### Windows

**mingw-w64, from macOS or Linux.** Install the `x86_64-w64-mingw32` toolchain and run `./example/image/build.sh windows-mingw`. `dlltool` turns the Node-API names into an import library. Our toolchain targets the Universal C Runtime, which is part of Windows 10 and later. This proves that the file links. It does not prove that Windows can load it.

**MSVC, on Windows.** We have not run this recipe. Open the *x64 Native Tools Command Prompt* of Visual Studio 2022, change to the repository root and run:

```bat
cmake -G Ninja -S example/image -B .build/image/windows-msvc -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl
cmake --build .build/image/windows-msvc
node test/pe-imports.mjs .build/image/windows-msvc/image.node
node test/image.test.mjs .build/image/windows-msvc/image.node
```

CMake downloads the same headers and creates `node.lib` with `lib.exe`. Both compilers use [the same delay-load hook](../example/image/windows/host.cpp). It finds Node-API in the running program, so the program does not have to be called `node.exe`. The MSVC build links the C runtime statically.

### Android

The script uses the NDK version from [versions.sh](../runtime/versions.sh). Copy `libimage.so` to `lib/arm64-v8a/` in the package, next to `libnode.so` and `libc++_shared.so`. Load it by its full path in the application's native library folder, which [the counter host](../example/android/Host.java) reads from `nativeLibraryDir`. ELF segments are aligned to 16 KB. The APK needs its own ZIP alignment.

### iOS

Build once per SDK. Copy the matching `Image.framework` into the `Frameworks` folder of the application beside `NodeMobile.framework`, sign both with your identity, then sign the application. The application needs `@executable_path/Frameworks` in its run path. [The counter example](../example/ios.sh) shows the complete packaging.

## Threads and ownership

```mermaid
sequenceDiagram
    participant M as Main thread
    participant W as Worker
    participant B as Binding
    participant C as C++ core
    M->>W: postMessage with pixels, buffer transferred
    Note over M: The sender's view is now empty
    W->>B: downscale(pixels, sizes)
    B->>B: Check type, sizes, limits and length
    alt Invalid argument
        B-->>W: Throw TypeError or RangeError
    else Valid
        B->>B: Create the result owned by JavaScript
        B->>C: Pointers and sizes
        C->>C: Read source, write result
        C-->>B: Return
        B-->>W: Uint8Array
    end
    W-->>M: postMessage with result, buffer transferred
```

1. **JavaScript owns all pixel memory.** The binding creates the result as an ordinary `ArrayBuffer` and the core writes into it. No finalizer is needed and no native allocation outlives the call.
2. **A pointer lives for one call.** The core receives borrowed memory and keeps nothing. Never store the pointer from `napi_get_typedarray_info`. The buffer can be transferred or collected later.
3. **Calls are synchronous.** They block the calling thread. Run long work in a worker. Loading the library in a worker does not move the work by itself.
4. **Each thread loads the library.** The operating system maps the file once and Node.js calls the registration function for each environment. The library has no global variables, so environments cannot disturb each other. A library that caches a `napi_ref` or `napi_env` needs `napi_set_instance_data`.
5. **Transfer instead of copying.** After a transfer the sender's array has length zero. The binding then reports a size mismatch instead of reading freed memory.
6. **Do not share memory that changes.** If you pass a view of a `SharedArrayBuffer`, no other thread may write to it during the call.
7. **Validate before touching pixels.** Read sizes as doubles and reject fractions, negative numbers, NaN and overflow. `napi_get_value_uint32` converts such values silently.

## Keep results identical

`premultiply` and `downscale` use whole numbers only. `coverage` uses doubles, and there the compiler matters. Clang and GCC may fuse a multiplication and an addition into one instruction with different rounding. The build disables this with `-ffp-contract=off`. When we built the core with `-ffp-contract=fast` on arm64, the parity test failed. MSVC gets `/fp:precise`.

[The test](../test/image.test.mjs) covers these cases:

* Hand-calculated values, every pair of colour and alpha, and an independent exact average using `BigInt`
* 300 generated images and polygons, compared byte by byte, with offset views and guard bytes around them
* Fixed output digests that must match on every platform
* Invalid types, sizes, coordinates and transferred buffers
* Two workers and the main thread working at the same time, then the main thread alone after both workers have stopped

## Decide with a measurement

A native version adds a build, a package and a test for every target. Keep it only where it pays for that.

```mermaid
flowchart TD
    Start["Profile the real application"] --> Hot{"Does this operation take noticeable time?"}
    Hot -->|No| Leave["Leave it in JavaScript"]
    Hot -->|Yes| Fast["Improve the JavaScript version first"]
    Fast --> Same{"Native output identical on every target?"}
    Same -->|No| Fix["Fix or drop the candidate"]
    Same -->|Yes| Loop{"Clear gain in A B B A B A A B runs?"}
    Loop -->|No| Drop["Remove the candidate, keep the data"]
    Loop -->|Yes| Whole{"Gain in the packaged application?"}
    Whole -->|No| Drop
    Whole -->|Yes| Ship["Ship it and remove the replaced path on that target"]
```

```sh
node test/image-bench.mjs out/image/mac/image.node .build/bench/my-mac
node test/image-report.mjs .build/bench
```

The runner starts eight fresh processes in the order A B B A B A A B, checks the output of every sample and saves all of them, including the warm-up. Close other programs first and look at the recorded load. [Our tables](image-performance.md) show one large gain, smaller ones, and one case where calling C++ is slower than staying in JavaScript.

## Troubleshooting

| System | Symptom | Check |
|---|---|---|
| Any | `Module did not self-register` or a missing export | The registration function must be visible: `napi_register_module_v1`. Hidden visibility is fine as long as `NAPI_MODULE_INIT` declares the entry. |
| Any | Works on the main thread and fails in a worker | Look for global state and for `NODE_MODULE`, the older registration macro. |
| Any | Output differs by one on some target | Floating-point contraction or fast-math flags. Compare the fixed digests first. |
| macOS | `symbol not found in flat namespace '_napi_…'` | The host program does not export Node-API. Check with `nm -gU <program>`. A stripped or statically linked host must keep these symbols. |
| macOS | `code signature … not valid for use in process` | With the Hardened Runtime, library validation expects the same team for program and library. Sign the library before the application. |
| macOS | Loading fails on another Mac | Compare `lipo -archs` and the minimum system shown by `vtool -show-build`. |
| Linux | `version 'GLIBC_2.…' not found` | The build machine is newer than the user's. Build in an older distribution. |
| Linux | `undefined symbol: napi_…` | An embedding host must export its symbols. Link the program with `-rdynamic` or use a shared `libnode`. |
| Windows | `The specified module could not be found` | Usually a dependency of the library, not the library itself. Run `node test/pe-imports.mjs <file>` or `dumpbin /dependents`. |
| Windows | Works in `node.exe` and fails in a renamed program | The import is not delayed or the hook is missing. The program must also export Node-API. |
| Windows | Node-API lives in a separate DLL | Return that module from [the hook](../example/image/windows/host.cpp) instead of the running program. |
| Android | `cannot locate symbol "napi_…"` | `libnode.so` must be in the package and listed as needed: `llvm-readelf -d libimage.so`. |
| Android | Fails only on devices with 16 KB pages | Check both the ELF segments and `zipalign -P 16`. All libraries in the package must comply. |
| Android | `libc++_shared.so not found` | Package one copy from the same NDK. Do not mix static and shared C++ runtimes when C++ objects cross libraries. |
| iOS | `Library not loaded: @rpath/…` | Check the run path, the framework name and that it is embedded, not only linked. |
| iOS | `building for iOS-simulator but linking … built for iOS` | Device and simulator builds are mixed. Both are arm64. Compare the platform with `vtool -show-build`. |
| iOS | Rejected signature after copying | Sign inner frameworks first, then the application. Any later change breaks the signature. |

## Adapt it

1. Write the JavaScript version and its tests first. It defines the result and stays useful in the browser.
2. Replace the functions in `core/`. Keep Node.js types out of it.
3. Add one binding per operation. Check everything, then call the core. Avoid one call per pixel or point.
4. Add new source files to the one list in [CMakeLists.txt](../example/image/CMakeLists.txt).
5. Run the parity test on each target you ship, inside the packaged application as well.

Loading rules and the difference between Node-API and the C++ embedding interface are in [the Node.js guide](node.md). Licenses of the headers and compiler runtimes are in [NOTICE.md](../NOTICE.md).
