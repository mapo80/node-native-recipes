#!/usr/bin/env bash
set -euo pipefail
export LC_ALL=C
sourceRoot="$(cd "$(dirname "$0")/.." && pwd)"
root="$(mktemp -d)"
trap 'rm -rf "$root"' EXIT
cp "$sourceRoot/build.sh" "$sourceRoot/.node-version" "$root/"
cp -R "$sourceRoot/runtime" "$root/"
here="$root/runtime" version="v$(cat "$root/.node-version")"
source "$here/cache.sh"
for system in mac android android-small ios ios-simulator; do
  case "$system" in mac) name=darwin-$(uname -m) ;; *) name="$system-arm64";; esac
  out="$root/out/$system"
  mkdir -p "$out"
  key="$(fingerprint)"
  printf '%s\n' "$key" > "$out/recipe"
  touch "$out/done"
  ! valid "$out" "$key" || exit 1
  while IFS= read -r item; do mkdir -p "$out/$(dirname "$item")"; echo "$item" > "$out/$item"; done < <(output_files)
  case "$system" in
    android-small) executable="$out/libnode.so" ;;
    mac|android) executable="$out/node" ;;
    *) executable="$out/NodeMobile.framework/NodeMobile" ;;
  esac
  chmod +x "$executable"
  manifest "$out" > "$out/artifacts.sha256"
  valid "$out" "$key"
  if [ "$(uname -s)" = Darwin ] || [ "${system%-small}" = android ]; then "$root/build.sh" "$system"; fi
  chmod -x "$executable"
  if valid "$out" "$key"; then echo "FAIL $system: a non-executable runtime was accepted"; exit 1; fi
  chmod +x "$executable"
  valid "$out" "$key"
  echo modified >> "$out/LICENSE"
  ! valid "$out" "$key" || exit 1
  echo LICENSE > "$out/LICENSE"
  valid "$out" "$key"
  rm "$out/LICENSE"
  ! valid "$out" "$key" || exit 1
  echo '# modification' >> "$here/without.txt"
  [ "$(fingerprint)" != "$key" ]
  cp "$sourceRoot/runtime/without.txt" "$here/without.txt"
  if [ "$system" != mac ]; then
    files=("$here/patches/${system%-simulator}"/*.patch)
    echo updated >> "${files[0]}"
    [ "$(fingerprint)" != "$key" ]
  fi
  echo "PASS: $system, no Git, missing and altered output, changed recipe"
done
