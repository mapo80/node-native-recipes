# Cross-compile libnode and a small launcher in a temporary Linux container.
image="portable-node-android:${key:0:12}"
docker build -q -t "$image" "$here/android"
options+=(--shared --dest-os=android --dest-cpu=arm64 --cross-compiling --openssl-no-asm --ninja)

# The temporary container belongs to this invocation. Neither a stale ID nor another project may be reused.
box="$(docker run --rm -d "$image" sleep infinity)"
finish_android() {
  docker rm -f "$box" >/dev/null 2>&1 || true
  rmdir "$lock"
}
trap finish_android EXIT
tar -cf - -C .. "$source" | docker exec -i "$box" tar -xf - -C /work
# Link host atomics explicitly and limit simultaneous linker memory usage.
in_box() { docker exec -w "/work/$source" -e CC=/opt/android/bin/clang -e CXX=/opt/android/bin/clang++ -e AR=/opt/android/bin/ar -e CC_host=clang-21 -e CXX_host=clang++-21 -e AR_host=llvm-ar-21 \
  -e LDFLAGS_host=-latomic -e GYP_LINK_CONCURRENCY=1 \
  -e GYP_DEFINES="host_os=linux OS=android target_arch=arm64 v8_target_arch=arm64 android_target_arch=arm64 android_ndk_path=/opt/android" "$box" "$@"; }
in_box ./configure "${options[@]}"
# Collect all independent compilation failures.
in_box ninja -C out/Release -k 0 -j"${JOBS:-4}" node
finish() {
  in_box sh -c '/opt/android/bin/strip out/Release/lib/libnode.so out/Release/node; ls -la out/Release/lib out/Release/node'
  for f in lib/libnode.so node; do docker cp -q "$box:/work/$source/out/Release/$f" "$to/$(basename "$f")"; done
  docker exec "$box" cat /opt/android/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so > "$to/libc++_shared.so"
}
