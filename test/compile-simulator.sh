#!/usr/bin/env bash
# Run the compiled synthesizer in a disposable iOS Simulator, without a window, and compare its samples with those of Node.js on the Mac.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
host="$root/out/compile/ios-simulator/host" js="$root/out/compile/js"
[ -x "$host" ] || { echo 'Build first: ./example/compile/build.sh ios-simulator' >&2; exit 1; }
runtime="$(xcrun simctl list runtimes -j | node -p 'JSON.parse(require("fs").readFileSync(0, "utf8")).runtimes.filter((r) => r.platform === "iOS" && r.isAvailable).at(-1).identifier')"
device="$(xcrun simctl create compile-check "${SIMULATOR_TYPE:-iPhone 17}" "$runtime")"
work="$(mktemp -d)"
trap 'xcrun simctl shutdown "$device" >/dev/null 2>&1 || true; xcrun simctl delete "$device" >/dev/null 2>&1 || true; rm -rf "$work"' EXIT
xcrun simctl boot "$device"
xcrun simctl bootstatus "$device" >/dev/null
xcrun simctl spawn "$device" "$host" "$js/score.f32" "$work/simulator.f32"
node "$js/play.mjs" "$js/score.f32" "$work/node.f32" >/dev/null
cmp "$work/simulator.f32" "$work/node.f32"
echo "Same samples in $runtime"
