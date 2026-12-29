#!/bin/sh
# Wraps the compiler. Adds -Oz or -Os last, so that it wins, for objects whose speed our measurements did not feel.
#   $1: 1 for the parts below, 2 for V8's optimizing compilers too (they run on threads of their own). $2: the compiler.
# Stays at -O3: V8's runtime, the paths between JavaScript and add-ons, libuv, zlib, and the ciphers and digests of a TLS connection.
far="$1" cc="$2"; shift 2
for out in "$@"; do case "$out" in obj/*.o) break ;; esac; done
small=""
case "$out" in
  obj/src/*js_native_api* | obj/src/*node_api* | obj/src/*node_buffer* | obj/src/*.env.o | obj/src/*callback* | obj/src/*async_wrap* | obj/src/*node_task_queue* | obj/src/*timers* | obj/src/*string_bytes*) ;;
  obj/deps/openssl/*/crypto/aes/* | obj/deps/openssl/*/crypto/modes/* | obj/deps/openssl/*/crypto/chacha/* | obj/deps/openssl/*/crypto/poly1305/* | obj/deps/openssl/*/crypto/sha/* | obj/deps/openssl/*/crypto/bn/* | obj/deps/openssl/*/crypto/ec/*) ;;
  obj/deps/openssl/* | obj/deps/icu-small/* | obj/tools/icu/* | obj/deps/nghttp2/* | obj/deps/cares/* | obj/deps/ncrypto/* | obj/deps/uvwasi/* | obj/deps/ada/* | obj/deps/merve/*) small=-Oz ;;
  obj/src/*) small=-Os ;;
  # V8's debugger, profiler, snapshot and start-up code
  obj/deps/v8/src/debug/* | obj/deps/v8/src/diagnostics/* | obj/deps/v8/src/profiler/* | obj/deps/v8/src/logging/* | obj/deps/v8/src/init/* | obj/deps/v8/src/snapshot/* | obj/deps/v8/src/bigint/* | obj/deps/v8/src/date/* | obj/deps/v8/src/temporal/* | obj/deps/v8/src/tracing/*) small=-Os ;;
  obj/deps/v8/src/compiler/* | obj/deps/v8/src/maglev/* | obj/deps/v8/src/wasm/* | obj/deps/v8/src/asmjs/*) [ "$far" -lt 2 ] || small=-Os ;;
esac
if command -v ccache >/dev/null; then exec ccache "$cc" "$@" $small; else exec "$cc" "$@" $small; fi
