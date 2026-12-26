# Prepare Metal shaders for an embedded Node.js app

[Mobile builds](mobile.md) · [Measured startup experiment](case-study.md#where-the-startup-time-went) · [Main benchmark](performance.md)

This recipe applies when a Node.js host drives a renderer that creates Metal libraries from generated source. It is optional. The worker benchmark needs only Node.js and the host-specific bridge.

## Know which layer is waiting

An embedded V8 instance can wait for a renderer even after JavaScript has finished submitting work. Trace the app's navigation, worker completion, shader translation, library creation and pipeline readiness on the same timeline. Use a monotonic timer such as [Node's performance.now()](https://nodejs.org/docs/v26.15.1/api/perf_hooks.html#performancenow) for elapsed intervals on one host. Use [process.cpuUsage()](https://nodejs.org/docs/v26.15.1/api/process.html#processcpuusagepreviousvalue) to measure CPU consumed by the process. GPU execution, process CPU and elapsed time answer different questions.

In the [measured case](case-study.md#where-the-startup-time-went), Dawn translated WebGPU shader stages to Metal Shading Language (MSL). The host intercepted the generated MSL immediately before library creation. Node.js stayed on the same version with the same V8 settings for both variants.

```mermaid
flowchart TD
    A["Build-time run with known inputs"] --> B["Record exact MSL bytes and compilation policy"]
    B --> C["Compile one library per distinct source and target"]
    C --> D["Package matching libraries before app signing"]
    E["Runtime request from renderer"] --> F{"Supported policy and matching source?"}
    F -->|Yes| G["Load the bundled library"]
    D -.-> G
    F -->|No| H["Use normal Metal source compilation"]
    G -->|Load failure| H
    G -->|Success| I["Create pipeline for the current GPU"]
    H --> I
```

Apple's [Metal libraries](https://developer.apple.com/documentation/metal/metal-libraries) contain intermediate representation. The host GPU still needs its own machine code and pipeline state. Metal library preparation is independent of permission to generate CPU machine code in V8. The [Simulator's graphics capabilities](https://developer.apple.com/documentation/metal/developing-metal-apps-that-run-in-simulator) can differ from a phone's.

## Build a small example

Use an Apple silicon Mac, Xcode with both iOS SDKs, the Metal Toolchain component and Node.js 26.15.1. Paste the following block into Bash. It generates an independent compute shader in a new temporary directory and builds libraries for both targets. No device or signing identity is used.

```bash
set -euo pipefail
out="$(mktemp -d)"
cat > "$out/scale.metal" <<'MSL'
#include <metal_stdlib>
using namespace metal;
kernel void scale(device float *values [[buffer(0)]], uint index [[thread_position_in_grid]]) {
    values[index] *= 2.0f;
}
MSL
key="$(node -e 'const fs = require("node:fs"), crypto = require("node:crypto");
  console.log(crypto.createHash("sha256").update(fs.readFileSync(process.argv[1])).digest("hex"))' "$out/scale.metal")"

for sdk in iphonesimulator iphoneos; do
  target=air64-apple-ios16.4
  if [ "$sdk" = iphonesimulator ]; then target="$target-simulator"; fi
  mkdir "$out/$sdk"
  output="$out/$sdk/$key.metallib"
  xcrun --sdk "$sdk" metal -target "$target" -std=metal3.0 -o "$output" "$out/scale.metal"
  test "$(head -c 4 "$output")" = MTLB
  file "$output"
done
printf 'Build products in %s\n' "$out"
```

Expect two distinct SDK directories containing the same digest filename. The header check only detects an obvious packaging error. Verify actual loading on each destination. See Apple's [precompilation guide](https://developer.apple.com/documentation/metal/building-a-shader-library-by-precompiling-source-files).

## Move it into a renderer

1. **Capture a representative run.** In an isolated development build, save only the exact UTF-8 bytes about to reach the Metal compiler. Use your own trusted inputs. Keep traces and private shader source out of public artifacts. Re-run after changing renderer versions, rendering settings or materials.
2. **Constrain the key.** Within one fixed compiler policy the filename can be the SHA-256 of the bytes. Partition builds by SDK, deployment target, compiler version, language, math settings, macros and any other relevant options. Include dependent headers or use self-contained generated sources. The example uses a fixed SDK header set. Skip variants such as strict math, invariance or shader logging until you have a matching build recipe and output tests.
3. **Bundle per target.** Compile separate libraries if generated functions reuse entry names. Check the source digest, library inventory and build identity before reusing a cache. Put only the matching target's libraries in the application resources before signing. Keep simulator and device products separate even on an arm64 Mac.
4. **Preserve normal compilation.** Compute the source key again at the existing library call. Under a matching policy, look up the bundled file and call [newLibraryWithURL:error:](https://developer.apple.com/documentation/metal/mtldevice/makelibrary%28url%3A%29?language=objc). For a missing or unusable library, call the original path with its original options. Let the graphics backend select functions and build the pipeline.
5. **Validate the boundary.** Test an all-hit scene, a mixed scene and an unknown source. Check actual library usage, pixel identity, deterministic state, startup time, memory and frame times. Alternate the control and candidate, keep all observations, and repeat on the target hardware.

The original renderer and its assets remain separate. The example above demonstrates the build step. The [trace](../evidence/case-study/metal-phases.csv) and [time series](../evidence/case-study/simulator.csv) document the larger experiment.
