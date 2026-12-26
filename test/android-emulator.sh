#!/usr/bin/env bash
# Use a fresh SDK emulator reserved for this diagnostic. Never use a default adb target.
set -euo pipefail
sdk="${ANDROID_HOME:?Set ANDROID_HOME to the Android SDK}"
root="$(cd "$(dirname "$0")/.." && pwd)" port=5584
out="$root/.build/android"
test -s "$out/Worker.apk"
export PATH="$sdk/cmdline-tools/latest/bin:$sdk/platform-tools:$sdk/emulator:$PATH"
export ANDROID_AVD_HOME="$root/.build/virtual"
mkdir -p "$ANDROID_AVD_HOME"
name="standaloneprobe$$"
avdmanager create avd --name "$name" --package 'system-images;android-35;google_apis;arm64-v8a' --device pixel_7 </dev/null
emulator -avd "$name" -port "$port" -no-window -no-audio -no-metrics -no-snapshot -no-boot-anim -memory 2048 -cores 2 -gpu host > "$out/emulator.log" 2>&1 &
run=$!
on_trial() { adb -s "emulator-$port" "$@"; }
finish() {
  if kill -0 "$run" 2>/dev/null; then kill "$run" 2>/dev/null || true; fi
  wait "$run" || true
  avdmanager delete avd --name "$name" >/dev/null || true
}
trap finish EXIT
for ((i=0;i<420;i++)); do
  kill -0 "$run" 2>/dev/null || { tail -25 "$out/emulator.log"; exit 1; }
  if [ "$(on_trial emu avd name 2>/dev/null | tr -d '\r' | sed -n '1p' || true)" = "$name" ]; then
    if [ "$(on_trial shell getprop sys.boot_completed 2>/dev/null | tr -d '\r' || true)" = 1 ]; then break; fi
  fi
  sleep 1
done
test "$(on_trial emu avd name | tr -d '\r' | sed -n '1p')" = "$name"
test "$(on_trial shell getprop sys.boot_completed | tr -d '\r')" = 1
on_trial install --no-incremental "$out/Worker.apk"
on_trial shell am start -n org.example.runtime/.Host
for ((i=0;i<60;i++)); do
  if on_trial exec-out run-as org.example.runtime cat files/result.json > "$out/result.tmp" 2>/dev/null && grep -q '^{' "$out/result.tmp"; then
    mv "$out/result.tmp" "$out/result.json"
    cat "$out/result.json"
    node "$root/test/check.mjs" "$out/result.json"
    exit 0
  fi
  sleep 1
done
on_trial logcat -d -s StandaloneWorker AndroidRuntime | tail -40
echo 'The Android worker did not report' >&2
exit 1
