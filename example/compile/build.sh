#!/usr/bin/env bash
# Compile the TypeScript synthesizer ahead of time and link it with the C host. Results go to out/compile/<target>.
# Targets: mac, ios-simulator, ios, android.
set -euo pipefail
target="${1:-mac}"
folder="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$folder/../.." && pwd)"
final="$root/out/compile/$target"

[ "$(uname -s)-$(uname -m)" = Darwin-arm64 ] || { echo 'This recipe was written for macOS on Apple silicon' >&2; exit 1; }
[ "$(node -p process.version)" = "v$(cat "$root/.node-version")" ] || { echo "Use Node.js $(cat "$root/.node-version")" >&2; exit 1; }
[ -d "$folder/node_modules/scriptc" ] || npm ci --prefix "$folder" --ignore-scripts --no-audit --no-fund
scriptc="$folder/node_modules/.bin/scriptc"

case "$target" in
  mac) triple= ;;
  ios-simulator) triple=aarch64-apple-ios-simulator ;;
  ios) triple=aarch64-apple-ios ;;
  android)
    triple=aarch64-linux-android
    command -v zig >/dev/null || { echo 'The compiler builds for Android with zig: https://ziglang.org/download' >&2; exit 1; }
    ndk="${ANDROID_NDK_HOME:-$HOME/Library/Android/sdk/ndk/29.0.14206865}/toolchains/llvm/prebuilt/darwin-x86_64/bin"
    [ -x "$ndk/aarch64-linux-android29-clang" ] || { echo "No NDK at $ndk. Set ANDROID_NDK_HOME" >&2; exit 1; } ;;
  *) echo 'Targets: mac, ios-simulator, ios, android' >&2; exit 1 ;;
esac

rm -rf "$final"
mkdir -p "$final"
cd "$folder"
# Every statement must compile: a construct that is left out would only fail when it runs.
"$scriptc" coverage library.ts --fail-on blockers > "$final/coverage.txt"
[ -z "$triple" ] || export SCRIPTC_TARGET="$triple"
"$scriptc" build --lib --profile library.json -o "$final/libsynth.a"
unset SCRIPTC_TARGET
# No call of the audio thread may put a number in a box: read from the LLVM text beside the archive.
node "$root/test/compile-boxes.mjs" "$final/library.lib.ll" Synth_command Synth_render

flags=(-O2 -Wall -Wextra host.c "$final/libsynth.a" -o "$final/host")
case "$target" in
  mac) clang "${flags[@]}" -framework CoreFoundation ;;
  ios-simulator) xcrun --sdk iphonesimulator clang -target arm64-apple-ios16.4-simulator "${flags[@]}" -framework CoreFoundation ;;
  ios) xcrun --sdk iphoneos clang -target arm64-apple-ios16.4 "${flags[@]}" -framework CoreFoundation ;;
  android) "$ndk/aarch64-linux-android29-clang" "${flags[@]}" -lm -llog ;;
esac
node strip.mjs "$root/out/compile/js"
wc -c "$final/libsynth.a" "$final/host" | sed '$d'
echo "Built $final"
