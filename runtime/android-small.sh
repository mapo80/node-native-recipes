# Cross-compile one libnode.so as small as we could make it without a measured loss of pace. See docs/small-android.md.
# Runs in a temporary Linux container, or directly on a Linux machine prepared like runtime/android/Dockerfile (/opt/android exists there).
# SMALL_LEVEL=1 keeps V8's optimizing compilers at -O3, for about 2.2 MB more.
options+=(--shared --dest-os=android --dest-cpu=arm64 --cross-compiling --openssl-no-asm --ninja)
box=""
if [ "$(uname -s)" != Linux ] || [ ! -x /opt/android/bin/clang ]; then
  image="portable-node-android:${key:0:12}"
  docker build -q -t "$image" "$here/android"
  box="$(docker run --rm -d "$image" sleep infinity)"
fi
tools="/tmp/node-small-${key:0:12}"
finish_small() {
  [ -z "$box" ] || docker rm -f "$box" >/dev/null 2>&1 || true
  rm -rf "$tools"
  rmdir "$lock"
}
trap finish_small EXIT
bare() { if [ -n "$box" ]; then docker exec -i "$box" "$@"; else "$@"; fi; }
[ -z "$box" ] || tar -cf - -C .. "$source" | bare tar -xf - -C /work
bare mkdir -p "$tools"
for file in cc.sh exports.map; do bare sh -c "cat > '$tools/$file' && chmod 755 '$tools/$file'" < "$here/small/$file"; done

# One section per function, unreachable ones dropped, identical ones folded where no address is compared. No unwind tables: neither Node nor V8 throws.
# Relocations in Android's packed form, readable from API 28 on. libc++ goes inside, so no libc++_shared.so has to be packaged for Node.
# The flags reach small helper programs of the build too. They define no such names, hence --undefined-version. finish checks the library itself.
sections='-ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables'
settings=(CC="$tools/cc.sh ${SMALL_LEVEL:-2} /opt/android/bin/clang" CXX="$tools/cc.sh ${SMALL_LEVEL:-2} /opt/android/bin/clang++" AR=/opt/android/bin/ar
  CC_host=clang-21 CXX_host=clang++-21 AR_host=llvm-ar-21 LDFLAGS_host=-latomic GYP_LINK_CONCURRENCY=1 CFLAGS="$sections" CXXFLAGS="$sections"
  LDFLAGS="-static-libstdc++ -Wl,--gc-sections -Wl,--icf=safe -Wl,--version-script=$tools/exports.map -Wl,--undefined-version -Wl,--pack-dyn-relocs=android+relr -Wl,--use-android-relr-tags -Wl,-O2"
  GYP_DEFINES="host_os=linux OS=android target_arch=arm64 v8_target_arch=arm64 android_target_arch=arm64 android_ndk_path=/opt/android")
in_box() { if [ -n "$box" ]; then docker exec -w "/work/$source" "$box" env "${settings[@]}" "$@"; else env "${settings[@]}" "$@"; fi; }
in_box ./configure "${options[@]}"
in_box ninja -C out/Release -k 0 -j"${JOBS:-4}" libnode
finish() {
  in_box sh -c 'names="$(/opt/android/bin/nm -D --defined-only out/Release/lib/libnode.so)"
    echo "$names" | grep -q " _ZN4node5StartEiPPc" && echo "$names" | grep -q " napi_create_function" || { echo "The entry point or Node-API is not exported" >&2; exit 1; }
    /opt/android/bin/strip out/Release/lib/libnode.so; ls -l out/Release/lib/libnode.so'
  if [ -n "$box" ]; then docker cp -q "$box:/work/$source/out/Release/lib/libnode.so" "$to/libnode.so"; else cp out/Release/lib/libnode.so "$to/"; fi
}
