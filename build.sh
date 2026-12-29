#!/usr/bin/env bash
# No checkout or prior app is needed. A successful build writes out/<target>.
set -euo pipefail
export LC_ALL=C JOBS="${JOBS:-4}"
root="$(cd "$(dirname "$0")" && pwd)" here=""
here="$root/runtime"
source "$here/versions.sh"
source "$here/cache.sh"
system="${1:-}" version="v$(cat "$root/.node-version")"
case "$system" in
  mac) name=darwin-$(uname -m) ;;
  android) name=android-arm64 ;;
  android-small) name=android-small-arm64 ;;
  ios|ios-simulator) name="$system-arm64" ;;
  *) echo 'Usage: ./build.sh mac|android|android-small|ios|ios-simulator' >&2; exit 2 ;;
esac
case "$system" in mac|ios|ios-simulator) [ "$(uname -s)" = Darwin ] || { echo 'Build on macOS' >&2; exit 1; } ;; esac
key="$(fingerprint)"
cache="$root/.build" final="$root/out/$system"
if valid "$final" "$key"; then echo "Verified $final"; exit 0; fi
mkdir -p "$cache" "$root/out"
lock="$cache/build.lock"
mkdir "$lock" || { echo 'Check the previous build before starting another' >&2; exit 1; }
trap 'rmdir "$lock"' EXIT
source="node-$version"
fetch_checked "https://nodejs.org/dist/$version/$source.tar.xz" "$cache/$source.tar.xz" "$NODE_SOURCE_SHA256"
stage="$cache/$key"
to="$stage/bin"
mkdir -p "$to"
if [ ! -e "$stage/unpacked" ]; then
  rm -rf "${stage:?}/${source:?}"
  tar -xJf "$cache/$source.tar.xz" -C "$stage"
  touch "$stage/unpacked"
fi
cd "$stage/$source"
if [ ! -d .patched ]; then
  # The recipe key changes with any patch. A failed patch leaves no reusable sources.
  rm -f "$stage/unpacked"
  for change in "$here/patches/${system%-simulator}"/*.patch; do
    [ ! -f "$change" ] || patch -p1 --fuzz=0 --forward < "$change"
  done
  if [ "$system" = android-small ]; then
    (cd "$here/small" && npm ci --ignore-scripts --no-audit --no-fund --silent)
    node "$here/small/lighten.mjs" .
    node "$here/small/pack.mjs" .
  fi
  mkdir .patched
  touch "$stage/unpacked"
fi
options=()
while read -r option _; do case "$option" in --*) options+=("$option") ;; esac; done < "$here/without.txt"
source "$here/${system%-simulator}.sh"
finish
cp LICENSE "$to/"
manifest "$to" > "$to/artifacts.sha256"
echo "$key" > "$to/recipe"
valid "$to" "$key"
cd "$root"
if [ -e "$final" ]; then mv "$final" "$cache/previous-$system-$(date +%s)-$$"; fi
mv "$to" "$final"
rm -rf "$stage"
echo "Verified $final"
