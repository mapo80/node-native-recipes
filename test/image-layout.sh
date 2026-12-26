#!/usr/bin/env bash
# Inspect every image library present in out/image. Pass target names to require them. Nothing is loaded here.
# Needs llvm-readobj from the pinned NDK or in LLVM_READOBJ for ELF files, and Xcode for the Apple targets.
set -euo pipefail
export LC_ALL=C
root="$(cd "$(dirname "$0")/.." && pwd)"
source "$root/runtime/versions.sh"
reader="${LLVM_READOBJ:-${ANDROID_HOME:-}/ndk/$ANDROID_NDK/toolchains/llvm/prebuilt/darwin-x86_64/bin/llvm-readobj}"
fail() { echo "FAIL $target: $1" >&2; exit 1; }
has() { grep -qE -- "$2" <<<"$1" || fail "expected $2"; }
hasnt() { ! grep -qE -- "$2" <<<"$1" || fail "unexpected $2"; }

if [ $# = 0 ]; then
  for folder in "$root"/out/image/*/; do [ ! -d "$folder" ] || set -- "$@" "$(basename "$folder")"; done
fi
[ $# -gt 0 ] || { echo 'Build a target with ./example/image/build.sh first' >&2; exit 1; }
for target in "$@"; do
  folder="$root/out/image/$target"
  [ -s "$folder/artifacts.sha256" ] || fail 'not built'
  (cd "$folder" && shasum -a 256 -c --quiet artifacts.sha256) || fail 'files changed after the build'
  case "$target" in
    linux | linux-container | linux-x64-cross | android)
      file="$folder/image.node"
      [ "$target" != android ] || file="$folder/libimage.so"
      info="$("$reader" --file-headers --needed-libs --program-headers --dyn-syms --version-info "$file")"
      case "$target" in linux-x64-cross) has "$info" 'Machine: EM_X86_64' ;; android) has "$info" 'Machine: EM_AARCH64' ;; *) has "$info" 'Machine: EM_(X86_64|AARCH64)' ;; esac
      needed="$(sed -n '/^NeededLibraries/,/^]/p' <<<"$info" | grep -E '\.so' | tr -d ' ')"
      detail=''
      if [ "$target" = android ]; then
        has "$needed" '^libnode\.so$'
        has "$needed" '^libc\+\+_shared\.so$'
        loads="$(awk '/Type: PT_LOAD/ {load=1} load && /Alignment:/ {print $2; load=0}' <<<"$info")"
        [ -n "$loads" ] || fail 'no load segments'
        for align in $loads; do [ "$align" -ge 16384 ] || fail "segment alignment $align"; done
        detail="LOAD $(sort -u <<<"$loads")"
      else
        hasnt "$needed" 'libstdc|libgcc'
        detail="$(grep -oE 'GLIBC_[0-9.]+' <<<"$info" | sort -Vu | tail -1)"
      fi
      has "$info" 'Name: napi_register_module_v1' ;;
    windows-mingw)
      detail="$(node "$root/test/pe-imports.mjs" "$folder/image.node")" ;;
    mac | ios | ios-simulator)
      file="$folder/image.node" expected=MACOS oldest=13.5
      case "$target" in ios) expected=IOS ;; ios-simulator) expected=IOSSIMULATOR ;; esac
      if [ "$target" != mac ]; then file="$folder/Image.framework/Image" oldest="$OLDEST"; fi
      info="$(xcrun vtool -show-build "$file")"
      [ "$(awk '$1=="platform" {print $2}' <<<"$info")" = "$expected" ] || fail 'wrong platform'
      [ "$(awk '$1=="minos" {print $2}' <<<"$info")" = "$oldest" ] || fail 'wrong minimum system'
      links="$(xcrun otool -L "$file")"
      if [ "$target" = mac ]; then
        hasnt "$links" NodeMobile
      else
        has "$links" '@rpath/Image\.framework/Image'
        has "$links" '@rpath/NodeMobile\.framework/NodeMobile'
        [ "$(plutil -extract MinimumOSVersion raw "$folder/Image.framework/Info.plist")" = "$OLDEST" ] || fail 'wrong Info.plist'
      fi
      codesign --verify --strict "${file%/Image}" || fail 'signature'
      has "$(xcrun nm -gU "$file")" '_napi_register_module_v1'
      detail="$expected $oldest $(xcrun lipo -archs "$file")" ;;
    *) fail 'unknown target' ;;
  esac
  echo "PASS $target $detail"
done
