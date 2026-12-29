#!/usr/bin/env bash
# Apply each patch series to clean copies of precisely the source files they touch. Does not build Node.
set -euo pipefail
export LC_ALL=C
root="$(cd "$(dirname "$0")/.." && pwd)" version=""
version="v$(cat "$root/.node-version")"
source "$root/runtime/cache.sh"
source "$root/runtime/versions.sh"
source="node-$version"
mkdir -p "$root/.build"
fetch_checked "https://nodejs.org/dist/$version/$source.tar.xz" "$root/.build/$source.tar.xz" "$NODE_SOURCE_SHA256"
stage="$(mktemp -d "$root/.build/check.XXXXXX")"
trap 'rm -rf "$stage"' EXIT
cd "$stage"
awk -v prefix="$source/" '/^--- a\// {print prefix substr($2,3)}' "$root"/runtime/patches/*/*.patch | sort -u > selection
test -s selection
tar -xJf "$root/.build/$source.tar.xz" -T selection
for target in ios android android-small; do
  cp -R "$source" "$target"
  for change in "$root/runtime/patches/$target"/*.patch; do
    echo "$target/$(basename "$change")"
    patch -d "$target" -p1 --fuzz=0 --forward < "$change"
  done
done
