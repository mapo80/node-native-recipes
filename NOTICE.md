# Node.js native build recipes

Copyright 2026 mapo80

Original scripts, examples, tests and documentation are licensed under the [Apache License, Version 2.0](LICENSE). See [the full terms](https://www.apache.org/licenses/LICENSE-2.0). Third-party code, including changes adapted from upstream patches and embedded upstream source fragments, retains its applicable notices and licenses.

This is an independent project. The upstream maintainers listed below have provided software, patches and documentation. No endorsement is implied. This repository distributes source recipes, a small example and measurement records. SDKs and native toolchains are acquired locally. The Node runtime is built locally, or taken from [the releases](https://github.com/mapo80/node-native-recipes/releases) for the small Android target.

## Node.js

* [Node.js 26.15.1](https://github.com/nodejs/node/tree/v26.15.1) and the bundled components retain their [license and third-party notices](notices/Node-LICENSE.txt). The full notice is copied from the pinned runtime source. The build copies it to each runtime output.
* [Node-API headers 1.9.0](https://registry.npmjs.org/node-api-headers/1.9.0) are downloaded during the sample build. Keep their [upstream license](https://github.com/nodejs/node-api-headers/blob/main/LICENSE) with any redistributed copy.
* [Source release checksums](https://nodejs.org/download/release/v26.15.1/SHASUMS256.txt) and the [pinned recipe](runtime/versions.sh) identify the source inputs. A digest check does not replace reviewing the provenance of those inputs.

## Image add-on

The image library in `example/image`, its JavaScript version, build files and tests are original work under the Apache License 2.0. They contain no third-party source. CMake downloads the Node-API headers named above, checks the pinned digest and puts [their MIT license](https://github.com/nodejs/node-api-headers/blob/main/LICENSE) next to each built library.

The stubs for Android, iOS and Windows are generated from the symbol names in that package. They are used for linking only.

Compiled libraries can contain compiler runtime code. The Linux and mingw-w64 builds link the GNU C++ runtime statically, which is covered by the GPL with the [GCC Runtime Library Exception](https://www.gnu.org/licenses/gcc-exception-3.1.html). The mingw-w64 build also contains parts of the [mingw-w64 runtime](https://www.mingw-w64.org/). The Android build uses the NDK's shared LLVM C++ runtime. Check the notices of your exact toolchain before you distribute a binary.

The Linux container uses the [official Node.js image](https://github.com/nodejs/docker-node) and Debian packages. The emulated x64 check downloads the official Node.js archive and QEMU into a temporary container. None of them is included in this repository.

## Compiled TypeScript

The synthesizer in `example/compile`, its host, build files and tests are original work under the Apache License 2.0. npm downloads the [scriptc](https://github.com/vercel-labs/scriptc) compiler and its runtime packs, version 0.6.0, under the [Apache License 2.0](https://github.com/vercel-labs/scriptc/blob/main/LICENSE). They are not part of this repository. Each compiled library contains parts of that runtime, which itself includes third-party code. The license texts are in `artifacts/licenses` of each installed `@scriptc/runtime-*` package. Keep those that apply with a program you distribute. The Android target uses [zig](https://github.com/ziglang/zig/blob/master/LICENSE), which is MIT licensed.

## OpenXR example

The app, the broker, the stand-in runtime and the scripts in `example/openxr` are original work under the Apache License 2.0. The build downloads [Khronos' OpenXR loader for Android 1.1.65](https://github.com/KhronosGroup/OpenXR-SDK-Source/releases/tag/release-1.1.65), checks its digest and puts its library into the example package. The loader and the headers are under the [Apache License 2.0](https://github.com/KhronosGroup/OpenXR-SDK-Source/blob/release-1.1.65/LICENSE), the headers also under the MIT license. Its archive carries the license text in `META-INF`. Keep it with a package you distribute.

[The patch for Monado](example/openxr/emulator/monado-25.1.0.patch) changes files of [Monado 25.1.0](https://gitlab.freedesktop.org/monado/monado/-/tree/v25.1.0), under the [Boost Software License 1.0](https://gitlab.freedesktop.org/monado/monado/-/blob/v25.1.0/LICENSES/BSL-1.0.txt). [The patch for hello_xr](example/openxr/emulator/hello_xr-1.1.65.patch) changes files of the OpenXR SDK, under the Apache License 2.0. Neither program is part of this repository.

## Mobile patches

The iOS series is adapted from [fogtape/nodejs-mobile, revision fd52c3a94792bb83846ad1d89587a9dd8199d09f](https://github.com/fogtape/nodejs-mobile/tree/fd52c3a94792bb83846ad1d89587a9dd8199d09f/patches), branch recipe-v26 for Node 26.12.1. The files retain their author credits and MIT notice references. They select the iOS changes for this Node release. See the [upstream license](https://github.com/fogtape/nodejs-mobile/blob/fd52c3a94792bb83846ad1d89587a9dd8199d09f/LICENSE) and the Node.js license above.

| Local patch | Upstream source |
|---|---|
| [01-configure-knows-ios.patch](runtime/patches/ios/01-configure-knows-ios.patch) | [build-Android-iOS-dest-os-and-toolchain-configure.py.patch](https://github.com/fogtape/nodejs-mobile/blob/fd52c3a94792bb83846ad1d89587a9dd8199d09f/patches/build-Android-iOS-dest-os-and-toolchain-configure.py.patch) |
| [02-compilers-settings.patch](runtime/patches/ios/02-compilers-settings.patch) | [build-mobile-platform-settings-in-common.gypi.patch](https://github.com/fogtape/nodejs-mobile/blob/fd52c3a94792bb83846ad1d89587a9dd8199d09f/patches/build-mobile-platform-settings-in-common.gypi.patch) |
| [03-libnode-for-a-framework.patch](runtime/patches/ios/03-libnode-for-a-framework.patch) | [build-mobile-targets-in-node.gyp-node.gypi.patch](https://github.com/fogtape/nodejs-mobile/blob/fd52c3a94792bb83846ad1d89587a9dd8199d09f/patches/build-mobile-targets-in-node.gyp-node.gypi.patch) |
| [04-v8-for-two-machines.patch](runtime/patches/ios/04-v8-for-two-machines.patch) | [build-v8-mobile-host-target-settings-in-v8-gypfiles.patch](https://github.com/fogtape/nodejs-mobile/blob/fd52c3a94792bb83846ad1d89587a9dd8199d09f/patches/build-v8-mobile-host-target-settings-in-v8-gypfiles.patch) |
| [05-gyp-knows-ios.patch](runtime/patches/ios/05-gyp-knows-ios.patch) | [build-gyp-mobile-flavor-handling-in-gyp-generators.patch](https://github.com/fogtape/nodejs-mobile/blob/fd52c3a94792bb83846ad1d89587a9dd8199d09f/patches/build-gyp-mobile-flavor-handling-in-gyp-generators.patch) |
| [06-no-terminal.patch](runtime/patches/ios/06-no-terminal.patch) | [src-mobile-platform-guards-in-node.cc-node_internals.patch](https://github.com/fogtape/nodejs-mobile/blob/fd52c3a94792bb83846ad1d89587a9dd8199d09f/patches/src-mobile-platform-guards-in-node.cc-node_internals.patch) |
| [07-trust-asked-of-the-system.patch](runtime/patches/ios/07-trust-asked-of-the-system.patch) | [src-crypto-mobile-adjustment-in-crypto_context.cc.patch](https://github.com/fogtape/nodejs-mobile/blob/fd52c3a94792bb83846ad1d89587a9dd8199d09f/patches/src-crypto-mobile-adjustment-in-crypto_context.cc.patch) |
| [08-libuv.patch](runtime/patches/ios/08-libuv.patch) | [deps-uv-mobile-libuv-patches.patch](https://github.com/fogtape/nodejs-mobile/blob/fd52c3a94792bb83846ad1d89587a9dd8199d09f/patches/deps-uv-mobile-libuv-patches.patch) |
| [09-no-trap-handler.patch](runtime/patches/ios/09-no-trap-handler.patch) | [deps-v8-disable-trap-handler-mobile-platform-tweaks.patch](https://github.com/fogtape/nodejs-mobile/blob/fd52c3a94792bb83846ad1d89587a9dd8199d09f/patches/deps-v8-disable-trap-handler-mobile-platform-tweaks.patch) |
| [10-words-of-webassembly.patch](runtime/patches/ios/10-words-of-webassembly.patch) | [deps-v8-guard-Wasm-only-postmortem-metadata.patch](https://github.com/fogtape/nodejs-mobile/blob/fd52c3a94792bb83846ad1d89587a9dd8199d09f/patches/deps-v8-guard-Wasm-only-postmortem-metadata.patch) |
| [11-cares-random.patch](runtime/patches/ios/11-cares-random.patch) | [deps-cares-guard-sys-random.h-on-iOS.patch](https://github.com/fogtape/nodejs-mobile/blob/fd52c3a94792bb83846ad1d89587a9dd8199d09f/patches/deps-cares-guard-sys-random.h-on-iOS.patch) |
| [12-zlib-openssl.patch](runtime/patches/ios/12-zlib-openssl.patch) | [deps-mobile-gyp-tweaks-zlib-openssl.patch](https://github.com/fogtape/nodejs-mobile/blob/fd52c3a94792bb83846ad1d89587a9dd8199d09f/patches/deps-mobile-gyp-tweaks-zlib-openssl.patch) |

[Android patch 01](runtime/patches/android/01-no-trap-handler.patch) follows the [Termux Node.js trap-handler patch at 19073550ff5dea330abb1dc9b58c74d464d2f7e0](https://github.com/termux/termux-packages/blob/19073550ff5dea330abb1dc9b58c74d464d2f7e0/packages/nodejs/deps-v8-src-trap-handler-trap-handler.h.patch). [Termux's license for package patches](https://github.com/termux/termux-packages/blob/19073550ff5dea330abb1dc9b58c74d464d2f7e0/LICENSE.md) points to the license of the package. Node.js is MIT licensed. [Android patch 02](runtime/patches/android/02-zlib-asks-the-processor.patch) is a local adjustment to the bundled zlib CPU detection code. Third-party source fragments remain subject to the applicable upstream notices.

## Small Android target

[The patches 03 to 06](runtime/patches/android-small) are local changes to Node.js and to the ICU, brotli and zstd files it bundles, and remain under the licenses of those projects. Patches 01 and 02 are those of the Android target. [lighten.mjs](runtime/small/lighten.mjs) uses the minifier of [rolldown](https://github.com/rolldown/rolldown/blob/main/LICENSE), MIT licensed, which npm downloads.

The library in the release contains Node.js with its bundled components and, linked statically, LLVM's libc++, libunwind and compiler-rt from Android NDK r29. The release carries [Node's license file](notices/Node-LICENSE.txt) and the two notice files of the NDK. Keep them with an app you distribute.

## Distribution checklist

* Keep the original copyright notices and licenses when redistributing source or compiled artifacts. Inventory the actual binaries you ship, including the NDK C++ runtime. The example APK and simulator app are local diagnostics.
* The Android image uses Debian, LLVM and an Android NDK sysroot. Review [the NDK](https://developer.android.com/ndk/downloads) and notices in your exact toolchain. The Dockerfile keeps NDK notices in the build environment. The sample does not assemble a complete product notice bundle.
* Xcode, platform SDKs, Playwright and browser downloads remain external tools. Review the applicable terms for your use. No Apple or Android SDK, signing key or device profile is included in this repository.
