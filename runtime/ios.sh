# Build one NodeMobile.framework per Apple SDK. Credits are in NOTICE.md.
# Use V8 lite mode without TurboFan, Maglev, JIT or native WebAssembly.
simulator=(); sdk=iphoneos platform=iPhoneOS triple=arm64-apple-ios$OLDEST
[ "$system" = ios ] || { simulator=(--ios-simulator); sdk=iphonesimulator platform=iPhoneSimulator triple=arm64-apple-ios$OLDEST-simulator; }
export CFLAGS=-g0 CXXFLAGS=-g0
export GYP_DEFINES="target_arch=arm64 host_os=mac target_os=ios oldest_ios=$OLDEST v8_enable_turbofan=0"
./configure "${options[@]}" --dest-os=ios --dest-cpu=arm64 --cross-compiling --enable-static --openssl-no-asm --v8-options=--jitless --v8-lite-mode --v8-disable-maglev \
  --disable-single-executable-application --without-node-code-cache --without-node-snapshot ${simulator[@]+"${simulator[@]}"}

make -j"${JOBS:-4}"
# V8 still references its compiler stub in lite mode.
make -C out v8_compiler BUILDTYPE=Release -j"${JOBS:-4}"
finish() {
  local framework="$to/NodeMobile.framework" libraries=() one
  for one in out/Release/*.a; do
    # Exclude host-side snapshot tools and test archives.
    case "$(basename "$one" .a)" in libnode | libv8_initializers* | libv8_init | libv8_compiler_for_mksnapshot* | libv8_turboshaft | libgtest* | libgmock* | *_test* | *cctest*) ;; *) libraries+=("$one") ;; esac
  done
  mkdir -p "$framework"
  # Expose the startup entry, Node-API and libuv. Strip unused code.
  printf '%s\n' '__ZN4node5StartEiPPc' '_napi_*' '_node_api_*' '_uv_*' > out/shown
  xcrun --sdk "$sdk" clang++ -target "$triple" -dynamiclib -install_name @rpath/NodeMobile.framework/NodeMobile -Wl,-exported_symbols_list,out/shown -Wl,-dead_strip \
    -Wl,-force_load,out/Release/libnode.a "${libraries[@]}" -framework CoreFoundation -framework Security -lc++ -o "$framework/NodeMobile"
  strip -x "$framework/NodeMobile"
  cat > "$framework/Info.plist" <<P
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>NodeMobile</string><key>CFBundleIdentifier</key><string>org.example.runtime.NodeMobile</string><key>CFBundleName</key><string>NodeMobile</string>
<key>CFBundlePackageType</key><string>FMWK</string><key>CFBundleShortVersionString</key><string>${version#v}</string><key>CFBundleVersion</key><string>${version#v}</string>
<key>MinimumOSVersion</key><string>$OLDEST</string><key>CFBundleSupportedPlatforms</key><array><string>$platform</string></array>
</dict></plist>
P
  cp LICENSE "$framework/LICENSE"
  codesign --force -s - --timestamp=none "$framework"
}
