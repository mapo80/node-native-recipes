#!/usr/bin/env bash
source "$(dirname "$0")/common.sh"
slice="${1:-ios-simulator}"
case "$slice" in
  ios-simulator) sdk=iphonesimulator; target=arm64-apple-ios$OLDEST-simulator; platform=iPhoneSimulator; expected=IOSSIMULATOR ;;
  ios) sdk=iphoneos; target=arm64-apple-ios$OLDEST; platform=iPhoneOS; expected=IOS ;;
  *) echo 'Usage: ./example/ios.sh [ios-simulator|ios]' >&2; exit 2 ;;
esac
out="$base/.build/$slice"
app="$out/Worker.app"
rm -rf "$app"
fw="$app/Frameworks"
mkdir -p "$fw/Counter.framework" "$app/sample"
cp -R "$base/out/$slice/NodeMobile.framework" "$fw/"
cp "$base"/example/shared/*.mjs "$app/sample/"
rm -rf "$fw/NodeMobile.framework/_CodeSignature"
plutil -replace CFBundleIdentifier -string org.example.runtime.NodeMobile "$fw/NodeMobile.framework/Info.plist"
[ "$(plutil -extract CFBundleSupportedPlatforms.0 raw "$fw/NodeMobile.framework/Info.plist")" = "$platform" ]
settings=(-target "$target" -O2 -F "$fw" -framework NodeMobile)
xcrun --sdk "$sdk" clang "${inc[@]}" "$base/example/count.c" -dynamiclib -install_name @rpath/Counter.framework/Counter "${settings[@]}" -o "$fw/Counter.framework/Counter"
xcrun --sdk "$sdk" clang++ -std=c++17 -fobjc-arc "$base/example/ios/main.mm" "${settings[@]}" -framework UIKit -framework Foundation -Wl,-rpath,@executable_path/Frameworks -o "$app/Worker"
write_plist() {
  local where="$1" kind="$2" name="$3"
  cat > "$where/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>$name</string>
<key>CFBundleIdentifier</key><string>org.example.runtime.$name</string>
<key>CFBundleName</key><string>$name</string>
<key>CFBundlePackageType</key><string>$kind</string>
<key>CFBundleShortVersionString</key><string>1.0</string>
<key>CFBundleVersion</key><string>1</string>
<key>MinimumOSVersion</key><string>$OLDEST</string>
<key>CFBundleSupportedPlatforms</key><array><string>$platform</string></array>
</dict></plist>
PLIST
}
write_plist "$app" APPL Worker
write_plist "$fw/Counter.framework" FMWK Counter
plutil -insert UIDeviceFamily -json '[1,2]' "$app/Info.plist"
plutil -insert UILaunchScreen -json '{}' "$app/Info.plist"
plutil -lint "$app/Info.plist"
for file in "$app/Worker" "$fw/Counter.framework/Counter" "$fw/NodeMobile.framework/NodeMobile"; do
  info="$(xcrun vtool -show-build "$file")"
  actual="$(awk '$1=="platform" {print $2}' <<<"$info")"
  [ "$actual" = "$expected" ]
  printf 'Platform %s\n' "$actual"
done
if [ "$slice" = ios-simulator ]; then
  for item in "$fw"/*.framework "$app"; do codesign --force -s - --timestamp=none "$item"; done
  codesign --verify --deep --strict "$app"
else
  echo "Device build only. This sample does not sign, install, or launch on physical hardware."
fi
echo "$app"
