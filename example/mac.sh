#!/usr/bin/env bash
source "$(dirname "$0")/common.sh"
runtime="$base/out/mac" out="$base/.build/mac"
mkdir -p "$out"
test "$("$runtime/node" -v)" = "$version"
xcrun clang -O2 -bundle -undefined dynamic_lookup "${inc[@]}" "$base/example/count.c" -o "$out/counter.node"
"$runtime/node" "$base/example/shared/main.mjs" "$out/counter.node" "$out/result.json"
node "$base/test/check.mjs" "$out/result.json"
