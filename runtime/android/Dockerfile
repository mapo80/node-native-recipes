# Host-native LLVM tools use the target sysroot and runtime libraries from Google's NDK.
# This lets a Linux arm64 builder use an NDK distribution with x86_64 host tools.
FROM debian:trixie-slim
# Android 10 and later for this reference host
ARG NDK=r29 NDK_SHA1=87e2bb7e9be5d6a1c6cdf5ec40dd4e0c6d07c30b LLVM=21 API=29
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates curl gnupg make ninja-build patch python3 unzip xz-utils g++ perl git cmake \
  && curl -fsSL https://apt.llvm.org/llvm-snapshot.gpg.key | gpg --dearmor -o /usr/share/keyrings/llvm.gpg \
  && echo "deb [signed-by=/usr/share/keyrings/llvm.gpg] https://apt.llvm.org/trixie/ llvm-toolchain-trixie-$LLVM main" > /etc/apt/sources.list.d/llvm.list \
  && apt-get update && apt-get install -y --no-install-recommends clang-$LLVM lld-$LLVM llvm-$LLVM libclang-rt-$LLVM-dev && rm -rf /var/lib/apt/lists/*
RUN set -e; cd /tmp; curl -fsSL --retry 3 -o ndk.zip https://dl.google.com/android/repository/android-ndk-$NDK-linux.zip; echo "$NDK_SHA1  ndk.zip" | sha1sum -c -; \
  unzip -q ndk.zip "android-ndk-$NDK/toolchains/llvm/prebuilt/linux-x86_64/sysroot/*" "android-ndk-$NDK/toolchains/llvm/prebuilt/linux-x86_64/lib/clang/*" "android-ndk-$NDK/NOTICE*" "android-ndk-$NDK/source.properties"; \
  mkdir -p /opt/android; mkdir /opt/android/bin; mv android-ndk-$NDK/toolchains/llvm/prebuilt/linux-x86_64/sysroot /opt/android/sysroot; mv android-ndk-$NDK/NOTICE* android-ndk-$NDK/source.properties /opt/android/; \
  cp -r "$(clang-$LLVM -print-resource-dir)" /opt/android/clang; rm -rf /opt/android/clang/lib; cp -r android-ndk-$NDK/toolchains/llvm/prebuilt/linux-x86_64/lib/clang/*/lib /opt/android/clang/lib; rm -rf /tmp/*
# Target wrappers and 16 KB maximum page size for arm64 shared objects.
RUN set -e; for c in clang clang++; do printf '#!/bin/sh\nexec /usr/bin/%s-%s --target=aarch64-linux-android%s --sysroot=/opt/android/sysroot -resource-dir=/opt/android/clang -fuse-ld=lld-%s -rtlib=compiler-rt -unwindlib=libunwind -Wno-unused-command-line-argument -Wl,-z,max-page-size=16384 "$@"\n' $c $LLVM $API $LLVM > /opt/android/bin/$c; chmod 755 /opt/android/bin/$c; done; \
  for t in ar ranlib strip nm objcopy readelf; do ln -s /usr/bin/llvm-$t-$LLVM /opt/android/bin/$t; done; \
  printf '#include <vector>\n#include <cstdio>\nint main(){std::vector<int> v{1,2};__atomic_fetch_add(&v[0],1,5);printf("%%d",v[0]);}' > /tmp/t.cc; /opt/android/bin/clang++ -o /tmp/t /tmp/t.cc; /opt/android/bin/readelf -d /tmp/t; rm /tmp/t*
WORKDIR /work
