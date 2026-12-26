#!/usr/bin/env bash
# Run after building the mobile hosts on macOS. No installation.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
source "$root/runtime/versions.sh"
for target in ios ios-simulator; do
  expected=IOS
  [ "$target" = ios ] || expected=IOSSIMULATOR
  app="$root/.build/$target/Worker.app"
  for path in Worker Frameworks/Counter.framework/Counter Frameworks/NodeMobile.framework/NodeMobile; do
    binary="$app/$path"
    xcrun lipo "$binary" -verify_arch arm64
    data="$(xcrun vtool -show-build "$binary")"
    test "$(awk '$1=="platform" {print $2}' <<<"$data")" = "$expected"
    test "$(awk '$1=="minos" {print $2}' <<<"$data")" = "$OLDEST"
    echo "PASS $target $path arm64 $expected $OLDEST"
  done
done
codesign --verify --deep --strict "$root/.build/ios-simulator/Worker.app"
sdk="${ANDROID_HOME:?Set ANDROID_HOME}"
reader="$sdk/ndk/$ANDROID_NDK/toolchains/llvm/prebuilt/darwin-x86_64/bin/llvm-readelf"
tools="$sdk/build-tools/36.0.0"
apk="$root/.build/android/Worker.apk"
"$tools/apksigner" verify "$apk"
"$tools/zipalign" -P 16 -c 4 "$apk"
tmp="$(mktemp -d "$root/.build/verify.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
for name in 'libc++_shared.so' libhost.so libcounter.so libnode.so; do
  unzip -p "$apk" "lib/arm64-v8a/$name" > "$tmp/$name"
  # Read the entire header before matching. An early pipe close can make llvm-readelf fail.
  header="$("$reader" -h "$tmp/$name")"
  test "$(awk '$1=="Machine:" {print $2}' <<<"$header")" = AArch64
  loads="$("$reader" -lW "$tmp/$name" | awk '$1=="LOAD" {print $NF}')"
  test -n "$loads"
  for align in $loads; do (( align >= 16384 )); done
  echo "PASS android $name arm64 LOAD $(echo "$loads" | sort -u)"
done
echo 'PASS APK signature and 16 KB zip alignment'
