#!/usr/bin/env bash
# Debug-only sample, on a Mac with the Android SDK and a JDK. No device is selected by this script.
source "$(dirname "$0")/common.sh"
sdk="${ANDROID_HOME:?Set ANDROID_HOME to the Android SDK}"
tools="$sdk/build-tools/36.0.0" jar="$sdk/platforms/android-35/android.jar"
bin="$sdk/ndk/$ANDROID_NDK/toolchains/llvm/prebuilt/darwin-x86_64/bin"
lib="$base/out/android"
src="$base/example/android"
out="$base/.build/android"
abi="$out/lib/arm64-v8a"
rm -rf "$out"
mkdir -p "$abi" "$out/classes" "$out/assets"
cp "$lib"/{libnode.so,libc++_shared.so} "$abi/"
cp "$base"/example/shared/*.mjs "$out/assets/"
link=(-shared -fPIC -O2 "-L$lib" -lnode "-Wl,-z,max-page-size=16384")
"$bin/aarch64-linux-android$ANDROID_API-clang" "${inc[@]}" "$base/example/count.c" "${link[@]}" -o "$abi/libcounter.so"
"$bin/aarch64-linux-android$ANDROID_API-clang++" -std=c++17 -stdlib=libc++ -nostdlib++ "$src/main.cpp" "${link[@]}" -lc++_shared -o "$abi/libhost.so"
"$tools/aapt2" link -I "$jar" -A "$out/assets" --manifest "$src/AndroidManifest.xml" -o "$out/unsigned.apk"
javac --release 11 -classpath "$jar" -d "$out/classes" "$src/Host.java"
"$tools/d8" --min-api "$ANDROID_API" --lib "$jar" --output "$out" "$out"/classes/org/example/runtime/*.class
cd "$out" || exit 1
zip -q -0 unsigned.apk classes.dex lib/arm64-v8a/*.so
"$tools/zipalign" -P 16 -f 4 unsigned.apk aligned.apk
# The key is local, ephemeral and cannot be used to update an installed package on a later build.
key="$(mktemp -d "$out/sign.XXXXXX")"
trap 'rm -rf "$key"' EXIT
umask 077
openssl rand -hex 18 > "$key/pw"
keytool -genkeypair -keystore "$key/debug.p12" -storetype PKCS12 -storepass:file "$key/pw" -alias local -keyalg RSA -keysize 2048 -validity 2 -dname 'CN=Local Example' -noprompt
"$tools/apksigner" sign --ks "$key/debug.p12" --ks-pass "file:$key/pw" --out Worker.apk aligned.apk
"$tools/apksigner" verify Worker.apk
echo "$out/Worker.apk"
