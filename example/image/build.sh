#!/usr/bin/env bash
# Build the image add-on for one target into out/image/<target>. Always starts from an empty build folder.
set -euo pipefail
export LC_ALL=C
target="${1:-}"
folder="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$folder/../.." && pwd)"
source "$root/runtime/versions.sh"
source "$root/runtime/cache.sh"
work="$root/.build/image/$target" final="$root/out/image/$target"
settings=(-DCMAKE_BUILD_TYPE=Release)
file=image.node

on_mac() { [ "$(uname -s)" = Darwin ] || { echo 'Build this target on macOS' >&2; exit 1; }; }

# Stream the sources into a temporary container, run the same script there and copy the result back.
in_container() {
  local inner="$1" name="image-addon-$$" image
  image="image-addon-linux:$(digest < "$folder/linux/Dockerfile" | cut -c1-12)"
  docker build -q -t "$image" "$folder/linux" >/dev/null
  docker run --rm -d --name "$name" "$image" sleep infinity >/dev/null
  # shellcheck disable=SC2064
  trap "docker rm -f '$name' >/dev/null 2>&1 || true" EXIT
  tar -C "$root" --exclude='._*' --no-xattrs -cf - .node-version runtime/versions.sh runtime/cache.sh example/image test | docker exec -i "$name" tar --no-same-owner -xf - -C /work
  docker exec -e JOBS="${JOBS:-4}" "$name" ./example/image/build.sh "$inner"
  if [ "$inner" = linux ]; then docker exec "$name" node test/image.test.mjs "/work/out/image/linux/$file"; fi
  rm -rf "${final:?}"
  mkdir -p "$final"
  docker cp -q "$name:/work/out/image/$inner/." "$final/"
  echo "Verified $final"
}

case "$target" in
  mac)
    on_mac
    # The same minimum as the official Node.js 26 binary.
    settings+=(-DCMAKE_OSX_ARCHITECTURES="$(uname -m)" -DCMAKE_OSX_DEPLOYMENT_TARGET=13.5)
    tools="$(xcrun clang++ --version | head -1)" ;;
  linux)
    [ "$(uname -s)" = Linux ] || { echo 'Build this target on Linux or use linux-container' >&2; exit 1; }
    tools="$(c++ --version | head -1)" ;;
  linux-container) in_container linux; exit ;;
  linux-x64-cross)
    if [ "$(uname -s)" != Linux ]; then in_container linux-x64-cross; exit; fi
    settings+=(-DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=x86_64 -DCMAKE_C_COMPILER=x86_64-linux-gnu-gcc -DCMAKE_CXX_COMPILER=x86_64-linux-gnu-g++)
    tools="$(x86_64-linux-gnu-g++ --version | head -1)" ;;
  windows-mingw)
    settings+=(-DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=AMD64 -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++)
    tools="$(x86_64-w64-mingw32-g++ --version | head -1)" ;;
  android)
    ndk="${ANDROID_HOME:?Set ANDROID_HOME to the Android SDK}/ndk/$ANDROID_NDK"
    # The application packages one shared C++ runtime for all its libraries.
    settings+=(-DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM="android-$ANDROID_API" -DANDROID_STL=c++_shared)
    file=libimage.so tools="Android NDK $ANDROID_NDK, API $ANDROID_API" ;;
  ios | ios-simulator)
    on_mac
    sdk=iphoneos
    [ "$target" = ios ] || sdk=iphonesimulator
    settings+=(-DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT="$sdk" -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET="$OLDEST")
    file=Image.framework tools="$(xcrun --sdk "$sdk" clang++ --version | head -1), $sdk $(xcrun --sdk "$sdk" --show-sdk-version)" ;;
  *) echo 'Usage: ./example/image/build.sh mac|linux|linux-container|linux-x64-cross|windows-mingw|android|ios|ios-simulator' >&2; exit 2 ;;
esac

rm -rf "${work:?}"
mkdir -p "$work" "$root/.build"
cmake -G Ninja -S "$folder" -B "$work" "${settings[@]}" > "$work/configure.log" || { cat "$work/configure.log" >&2; exit 1; }
cmake --build "$work" -j "${JOBS:-4}"
stage="$work/result"
mkdir "$stage"
cp -R "$work/$file" "$stage/"
cp "$work/headers/package/LICENSE" "$stage/node-api-headers-LICENSE.txt"
case "$target" in ios | ios-simulator) codesign --force -s - --timestamp=none "$stage/$file" ;; esac
printf 'target %s\ntools %s\n' "$target" "$tools" > "$stage/build.txt"
(cd "$stage" && find . -type f ! -name artifacts.sha256 | sort | while IFS= read -r part; do shasum -a 256 "$part"; done) > "$work/artifacts.sha256"
mv "$work/artifacts.sha256" "$stage/"
rm -rf "${final:?}"
mkdir -p "$(dirname "$final")"
mv "$stage" "$final"
echo "Built $final/$file"
