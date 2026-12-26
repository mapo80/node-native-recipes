#!/usr/bin/env bash
# Only a new, disposable simulator. No window and no interaction with an existing device.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)" identifier=org.example.runtime.Worker
out="$root/.build/ios-simulator"
test -x "$out/Worker.app/Worker"
sim() { xcrun simctl "$@"; }
id="$(sim create node-standalone-trial 'iPhone 17')"
trap 'sim shutdown "$id" >/dev/null 2>&1 || true; sim delete "$id" >/dev/null 2>&1 || true' EXIT
sim boot "$id"
sim bootstatus "$id" >/dev/null
sim install "$id" "$out/Worker.app"
sim launch "$id" "$identifier"
data="$(sim get_app_container "$id" "$identifier" data)/Library/Application Support/result.json"
for ((i=0;i<80;i++)); do
  if [ -s "$data" ]; then
    grep -q '^{' "$data" || { sleep 1; continue; }
    cp "$data" "$out/result.json"
    cat "$out/result.json"
    node "$root/test/check.mjs" "$out/result.json"
    exit 0
  fi
  sleep 1
done
sim spawn "$id" log show --last 3m --predicate 'process == "Worker"' --style compact | tail -40 || true
echo 'The worker did not report a measurement' >&2
exit 1
