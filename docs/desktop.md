# Desktop · macOS arm64

[Overview](../README.md) · [Results](../RESULTS.md) · [Browser](browser.md) · [Mobile](mobile.md) · [Node.js internals](node.md)

Use this recipe when you own the application process, need JavaScript modules and want to call native code in batches. The sample is a command-line process. A GUI, installer, signing workflow and updater are outside this example.

## Prepare a Mac

The reference host is an Apple M2 Pro, macOS 26.3, Xcode 26.2. Use a developer installation of Node.js 26.15.1 for the checks, Bash, Python 3, Xcode command line tools, make, curl, tar with xz support, patch and shasum. Check the [pinned Node.js build prerequisites](https://github.com/nodejs/node/blob/v26.15.1/BUILDING.md). Run from the repository root in a writable location with plenty of free disk space. Use a short path without spaces.

```sh
uname -m
xcodebuild -version
xcrun --find clang
python3 --version
node --version
./test/cache.sh
JOBS=4 ./build.sh mac
./out/mac/node --version
./example/mac.sh
node test/check.mjs .build/mac/result.json
```

`build.sh` checks the source digest, configures the reduced feature set and runs make with debug information disabled. The host command `node` runs the tests. The command `./out/mac/node` runs the example with the runtime you just built. Check this distinction first if an installed developer tool works and your packaged application fails.

## How the extension works

[The build script](../example/mac.sh) fetches verified C headers, selects `NAPI_VERSION=8` and asks clang for a bundle with dynamic symbol lookup. [The host](../example/shared/main.mjs) loads `.build/mac/counter.node` using the explicit path. The worker loads the same stateless add-on in its own Node environment. A view starting two bytes into a typed array catches code that assumes a zero offset.

```mermaid
sequenceDiagram
    participant H as Desktop process
    participant W as Node worker
    participant C as Node-API add-on
    H->>C: Check type, offset and empty array
    H->>W: Start worker with a packaged library path
    W->>W: Compute fixture and time JS batches
    W->>C: Pass Uint16Array views
    C-->>W: Return counts
    W-->>H: Send fixture and raw elapsed times
    H->>H: Check parity and save result.json
```

The add-on retains no JavaScript handles and stores no environment in global state. A library that does so needs per-environment initialization and cleanup. Read [Node.js on loading add-ons in workers](https://nodejs.org/docs/v26.15.1/api/addons.html#worker-support) and [Node-API](https://nodejs.org/docs/v26.15.1/api/n-api.html).

## Before shipping

* Use the feature table in [the Node.js guide](node.md). This runtime omits npm, the inspector and built-in TypeScript handling. Build and bundle on your development machine.
* Test your packaged process and its libraries with your real signing configuration. On macOS, review [the Hardened Runtime and JIT entitlement](https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.security.cs.allow-jit). This local run does not establish notarization, sandbox or store compatibility.
* Linux and Windows can run the pure JavaScript checks with a compatible Node installation. The compiler flags here target Mach-O bundles. For those systems start from [upstream platform instructions](https://github.com/nodejs/node/blob/v26.15.1/BUILDING.md), build an add-on for the actual ABI, and run equivalent tests. This repository has no verified Linux or Windows build of the runtime or a desktop application. [The image add-on](image.md) does build for both systems: it ran in Linux and is linked but not run for Windows.

## Troubleshooting

| Symptom | First check |
|---|---|
| Runtime reports the wrong version | Run `./out/mac/node -v` and compare with `.node-version`. |
| Loading the library fails | Compare `file ./out/mac/node .build/mac/counter.node`, the absolute path and the signing policy. |
| Worker fails while the main thread succeeds | Check add-on initialization per environment. Run `node test/timing.mjs` to isolate the JavaScript worker. |
| Results change after an SDK upgrade | Build from a fresh directory. The cache key records source inputs and excludes the installed SDK. |
