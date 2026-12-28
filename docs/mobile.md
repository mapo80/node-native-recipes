# Mobile · Android and iOS

[Overview](../README.md) · [Results](../RESULTS.md) · [Desktop](desktop.md) · [Browser](browser.md) · [Node.js internals](node.md)

Use a native mobile host when the app needs platform UI, a packaged JavaScript runtime and local native extensions. This example starts **one finite Node.js job per process**, keeps UI work on the main thread and writes a report to app-private storage. It needs no server, user account, downloaded code or runtime npm installation.

```mermaid
sequenceDiagram
    participant UI as Activity or UIKit
    participant H as Host thread
    participant N as Node.js
    participant W as Worker
    UI->>H: Provide packaged code, library and data paths
    H->>N: Call node::Start once
    N->>N: Load add-on and check typed arrays
    N->>W: Start shared module
    W->>W: Check results and time JS and C
    W-->>N: Return samples
    N->>N: Write result.json
    N-->>H: Return process exit code
    H-->>UI: Queue status on main thread
```

| Decision | Android | iOS |
|---|---|---|
| Host | Activity → Java thread → JNI | UIKit → NSThread → Objective-C++ |
| Runtime | `libnode.so` and shared libc++ | `NodeMobile.framework` for the selected SDK |
| Add-on | `libcounter.so` | `Counter.framework` |
| JavaScript | Bundled assets copied to the app's files directory | Bundled read-only modules |
| Output | `files/result.json` | `Library/Application Support/result.json` |
| WebAssembly probe | Validated the empty module | Unavailable in this build |
| Minimum configured OS | API 29, arm64-v8a | iOS 16.4, arm64 |
| Execution evidence | API 35 emulator | iOS 26.2 Simulator |

**Host prerequisites.** Use macOS on Apple silicon, Bash, Node.js 26.15.1, Python 3, Xcode and its command line tools, make, curl, patch, shasum and an xz-capable tar. Start from the root of a clean checkout. Use `./test/patches.sh` before compiling. Review the [upstream requirements](https://github.com/nodejs/node/blob/v26.15.1/BUILDING.md) and [the reduced feature set](node.md).

## Android

### Prepare the tools

Use a Docker engine with a Linux build environment for Node, a local JDK with `javac` and `keytool` for the sample, OpenSSL, zip and unzip. Install the Android command-line tools. Set `ANDROID_HOME` to your SDK. The sample uses the macOS NDK host directory. The Linux container builds only the runtime.

```sh
export ANDROID_HOME="$HOME/Library/Android/sdk"
export PATH="$ANDROID_HOME/cmdline-tools/latest/bin:$ANDROID_HOME/platform-tools:$ANDROID_HOME/emulator:$PATH"
java -version
docker version
sdkmanager --list_installed
```

Install missing packages through Android Studio or `sdkmanager` according to the terms that apply to your environment.

```sh
sdkmanager "platform-tools" "platforms;android-35" "build-tools;36.0.0" \
  "ndk;29.0.14206865" "emulator" "system-images;android-35;google_apis;arm64-v8a"
```

### Build and test

```sh
JOBS=4 ./build.sh android
./example/android.sh
./test/android-emulator.sh
node test/check.mjs .build/android/result.json
```

1. [The container](../runtime/android/Dockerfile) pairs host LLVM 21 with the Android NDK r29 sysroot and runtime libraries. [The build](../runtime/android.sh) uses separate host and target compilers, Ninja and one linker at a time. A temporary container is removed at exit. Docker may keep the build image and layers.
2. [The APK script](../example/android.sh) builds the C counter and [JNI bridge](../example/android/main.cpp), compiles [the Activity](../example/android/Host.java), bundles four arm64 libraries and the modules, then aligns and signs a **debug** APK with a fresh throwaway key. The launcher in `out/android/node` is separate from the APK. Each new key prevents updating an earlier installation in place.
3. [The test](../test/android-emulator.sh) creates an isolated API 35 AVD on port 5584. Keep that port free. Allow at least 8 GiB of free space on the volume holding the project after building the APK. The reference emulator required 7,372.8 MiB to create its data partition. If this check fails, choose a checkout on a volume with more room. It checks the AVD name, targets that serial, installs the APK, waits for the report and removes its own AVD. It never uses an unspecified adb device. Boot failures are logged in `.build/android/emulator.log`.

### Android-specific issues

* The V8 trap-handler patch keeps host snapshot tools and target code consistent. It does not impose iOS JIT restrictions on Android. The zlib patch handles CPU detection in this build. See [patch provenance](../NOTICE.md).
* Link and inspect **every** shared library. ZIP alignment and ELF LOAD segment alignment are independent checks. Run `./test/layout.sh` after both iOS builds as well. Then test on a 16 KB environment using [Android's page-size guidance](https://developer.android.com/guide/practices/page-sizes).
* The sample has `android:debuggable="true"`, target SDK 35 and extracts native libraries. For distribution, own the release key, use a release manifest, recheck current target API requirements and test the actual delivered package. [Android ABI guidance](https://developer.android.com/ndk/guides/abis) covers the platform choices.

## iOS

### Select the correct SDK

Use Xcode 26.2 on Apple silicon for the reference setup. The simulator script needs an installed iOS runtime supporting iPhone 17. Both targets use arm64. Their Mach-O platform identifiers, target triples and framework builds differ.

```sh
xcodebuild -version
xcrun --sdk iphonesimulator --show-sdk-version
xcrun --sdk iphoneos --show-sdk-version
xcrun simctl list runtimes
JOBS=4 ./build.sh ios-simulator
./example/ios.sh ios-simulator
./test/ios-simulator.sh
node test/check.mjs .build/ios-simulator/result.json
```

[The simulator test](../test/ios-simulator.sh) creates a disposable device, boots it, installs the ad hoc signed sample, reads its own data container and removes the device. It leaves other simulators alone. To check a physical-device build without installing anything, use the other SDK.

```sh
JOBS=4 ./build.sh ios
./example/ios.sh ios
# Once the Android APK and both Apple variants exist
./test/layout.sh
```

[The iOS build](../runtime/ios.sh) links Node and its dependencies into a dynamic framework and exports a limited symbol set. [The sample](../example/ios.sh) builds a separate framework for the extension, sets the run path and checks the SDK platform. For a larger C++ library, [the image add-on](image.md#ios) builds one framework per SDK with CMake. The iPhoneOS output in `.build/ios/Worker.app` has no device provisioning or distribution signature. It requires your own identifiers, signing identity, provisioning and install process.

Before you tune anything else on a phone, read [two runtime settings that mattered on a physical iPhone](ios-runtime.md). If your app draws with the GPU, continue with [graphics on phones](phone-graphics.md). For a headset, see [OpenXR on Android](openxr.md).

### Install on your own iPhone

The simulator uses the Mac's processor, so only a physical phone tells you how fast the app is. We used these steps for the separate application, on an iPhone X with iOS 16.7. The sample in this repository has not been through them.

1. **Get a profile.** Add your Apple account in Xcode. Make an empty iOS app project with the bundle identifier you want, choose your team and press Run once with the phone connected. Xcode registers the phone and downloads a provisioning profile. With a free personal team the profile lasts seven days.
2. **Allow it on the phone.** From iOS 16 on, turn on Developer Mode under Settings, Privacy & Security. Then trust your developer certificate under Settings, General, VPN & Device Management. Install later builds over the old one: after removing the app we would have had to trust the certificate again.
3. **Sign from the inside out.** Every framework, `.dylib` and `.node` file needs a signature, and the app comes last. The bundle identifier must match the profile.

```sh
app=".build/ios/Worker.app"
profile="/path/to/your.mobileprovision"
identity="YOUR_CERTIFICATE_SHA1"      # security find-identity -v -p codesigning

security cms -D -i "$profile" > profile.plist
plutil -extract Entitlements xml1 -o entitlements.plist profile.plist
cp "$profile" "$app/embedded.mobileprovision"
find "$app" \( -name '*.framework' -o -name '*.dylib' -o -name '*.node' \) -prune -print0 |
  while IFS= read -r -d '' part; do codesign -f -s "$identity" --timestamp=none "$part"; done
codesign -f -s "$identity" --timestamp=none --entitlements entitlements.plist "$app"
codesign --verify --deep --strict "$app"
```

4. **Install it.** Apple's `xcrun devicectl` works with iOS 17 and later. For the older phone we used [pymobiledevice3](https://github.com/doronz88/pymobiledevice3), a separate GPL-3.0 tool: `pymobiledevice3 apps install "$app"`. Its other commands copy the app's Documents folder back to the Mac and take a screenshot of the real screen.
5. **Compare the screen with your own measurements.** Our first build ran and reported good frames while the screen was black, because its window had been opened hidden.

If you have more than one certificate in the keychain, name the one you mean by its fingerprint. A name can match several.

### Why these constraints matter

* Apple's [runtime security model](https://support.apple.com/guide/security/sec15bfe098e/web) restricts executable memory. This ordinary app assumes no special entitlement. [V8's JIT-less strategy](https://v8.dev/blog/jitless) keeps generated machine code out of the runtime path. The recipe disables the optimizing compilers, snapshot and native WebAssembly. A browser's behavior cannot be assumed for embedded Node.
* [Apple's alternative browser engine entitlements](https://developer.apple.com/support/alternative-browser-engines/) have specific eligibility and usage requirements. The sample does not depend on them. Review [App Review Guidelines 2.5.2 and 2.5.6](https://developer.apple.com/app-store/review/guidelines/#software-requirements) for your application. Packaging a working binary gives no assurance of approval.
* Keep the UIKit thread responsive. Move expensive deterministic preprocessing to the build or a bundled native implementation. Check the numerical result and [watchdog behavior](https://developer.apple.com/documentation/xcode/addressing-watchdog-terminations) on real hardware. A worker alone does not make an interpreted algorithm inexpensive.

If a graphics app still waits after JavaScript work is complete, profile the renderer. The [Metal recipe](metal.md) explains how to identify repeated shader work and keep separate iOS device and simulator artifacts. The worker example runs without Metal.

## What to verify on a phone

Test cold launch, interruptions during work, background and foreground, app termination, a clean reinstall and a storage failure. Record OS, device, page size where applicable, temperature, memory pressure and the exact binary. Compare repeated runs of the same workload. On iOS record Safari separately. On Android record the actual browser and ABI. Keep UI startup, worker compute time and battery consumption in separate columns.

Common failures include a wrong SDK slice, an unloaded C++ runtime, missing exported symbols, dynamic imports absent from the app bundle, and an extension that keeps process-global state across worker environments. For first diagnosis see [the boundary checklist](node.md#diagnosis).
