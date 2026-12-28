#!/usr/bin/env bash
# Two debug packages for a Mac with the Android SDK and a JDK: the OpenXR example, and the test broker that a phone needs. No device is selected by this script.
source "$(dirname "$0")/common.sh"
sdk="${ANDROID_HOME:?Set ANDROID_HOME to the Android SDK}"
tools="$sdk/build-tools/36.1.0" jar="$sdk/platforms/android-36/android.jar"
bin="$sdk/ndk/$ANDROID_NDK/toolchains/llvm/prebuilt/darwin-x86_64/bin"
src="$base/example/openxr" lib="$base/out/android" out="$base/.build/openxr"
source "$src/versions.sh"
aar="$base/.build/openxr-loader-$OPENXR.aar"
fetch_checked "https://github.com/KhronosGroup/OpenXR-SDK-Source/releases/download/release-$OPENXR/openxr_loader_for_android-$OPENXR.aar" "$aar" "$OPENXR_LOADER_SHA256"
rm -rf "$out"
mkdir -p "$out/loader"
unzip -q "$aar" -d "$out/loader"

# The key is local and only for tests. It stays in .build, so that a later build can replace an installed one.
key="$base/.build/openxr-key"
if [ ! -s "$key/debug.p12" ]; then
  mkdir -p "$key"
  chmod 700 "$key"
  openssl rand -hex 18 > "$key/pw"
  keytool -genkeypair -keystore "$key/debug.p12" -storetype PKCS12 -storepass:file "$key/pw" -alias local -keyalg RSA -keysize 2048 -validity 90 -dname 'CN=Local Example' -noprompt
fi

# finish <work folder> <manifest> <java folder> <name>: what stands in lib/ and assets/ of the work folder goes in as it is
finish() {
  local work="$1" manifest="$2" java="$3" name="$4" assets=()
  mkdir -p "$work/classes"
  [ ! -d "$work/assets" ] || assets=(-A "$work/assets")
  "$tools/aapt2" link -I "$jar" ${assets[@]+"${assets[@]}"} --manifest "$manifest" -o "$work/unsigned.apk"
  javac --release 11 -classpath "$jar" -d "$work/classes" "$java"/*.java
  find "$work/classes" -name '*.class' -print0 | xargs -0 "$tools/d8" --min-api "$ANDROID_API" --lib "$jar" --output "$work"
  (cd "$work" && zip -q -0 unsigned.apk classes.dex && { [ ! -d lib ] || zip -q -0 unsigned.apk lib/arm64-v8a/*.so; })
  "$tools/zipalign" -P 16 -f 4 "$work/unsigned.apk" "$work/aligned.apk"
  "$tools/apksigner" sign --ks "$key/debug.p12" --ks-pass "file:$key/pw" --out "$out/$name.apk" "$work/aligned.apk"
  "$tools/apksigner" verify "$out/$name.apk"
  rm -rf "$work"
  echo "$out/$name.apk"
}

cxx=("$bin/aarch64-linux-android$ANDROID_API-clang++" -std=c++17 -O2 -fPIC -shared -Wall -Wextra -Wno-missing-field-initializers -stdlib=libc++ -nostdlib++ "-Wl,-z,max-page-size=16384" "-I$out/loader/prefab/modules/headers/include")
abi="$out/app/lib/arm64-v8a"
mkdir -p "$abi" "$out/app/assets"
cp "$lib"/{libnode.so,libc++_shared.so} "$out/loader/jni/arm64-v8a/libopenxr_loader.so" "$abi/"
cp "$src"/app/*.mjs "$out/app/assets/"
"${cxx[@]}" "${inc[@]}" "$src/app/xr.cpp" "-L$abi" -lnode -lopenxr_loader -lEGL -lGLESv3 -landroid -llog -lc++_shared -o "$abi/libxr.so"
cp -R "$out/app" "$out/headset"
finish "$out/app" "$src/app/AndroidManifest.xml" "$src/app" Example
finish "$out/headset" "$src/headset/AndroidManifest.xml" "$src/app" Headset

abi="$out/standin/lib/arm64-v8a"
mkdir -p "$abi"
"${cxx[@]}" "$src/standin/runtime.cpp" -lEGL -lGLESv3 -landroid -llog -lc++_static -lc++abi -o "$abi/libstandin.so"
finish "$out/standin" "$src/standin/AndroidManifest.xml" "$src/standin" StandIn

finish "$out/broker" "$src/broker/AndroidManifest.xml" "$src/broker" Broker
