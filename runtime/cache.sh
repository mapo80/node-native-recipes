# Sourced by build.sh and its tests. The caller sets root, here, system, version and name.
digest() { shasum -a 256 | cut -d' ' -f1; }
fingerprint() {
  (
    cd "$root" || return 1
    printf '%s\n' "$name" "$version"
    shasum -a 256 build.sh runtime/{cache.sh,versions.sh,without.txt} "runtime/${system%-simulator}.sh"
    case "$system" in android*) shasum -a 256 runtime/android/Dockerfile ;; esac
    if [ "$system" = android-small ]; then printf '%s\n' "${SMALL_LEVEL:-2}"; shasum -a 256 runtime/small/{cc.sh,exports.map,lighten.mjs,pack.mjs,package.json,package-lock.json}; fi
    for change in "runtime/patches/${system%-simulator}"/*.patch; do
      if [ -f "$change" ]; then shasum -a 256 "$change"; fi
    done
  ) | digest
}
output_files() {
  case "$system" in
    mac) echo node ;;
    android) printf '%s\n' node libnode.so libc++_shared.so ;;
    android-small) echo libnode.so ;;
    ios|ios-simulator) printf '%s\n' NodeMobile.framework/{NodeMobile,Info.plist,LICENSE} ;;
    *) return 1 ;;
  esac
  echo LICENSE
}
manifest() {
  (cd "$1" && while IFS= read -r part; do
    [ -s "$part" ] || return 1
    shasum -a 256 "$part" || return 1
  done < <(output_files))
}
valid() {
  case "$system" in
    android-small) [ -x "$1/libnode.so" ] || return 1 ;;
    mac|android) [ -x "$1/node" ] || return 1 ;;
    ios|ios-simulator) [ -x "$1/NodeMobile.framework/NodeMobile" ] || return 1 ;;
    *) return 1 ;;
  esac
  [ -s "$1/recipe" ] && [ "$(cat "$1/recipe")" = "$2" ] &&
  [ -s "$1/artifacts.sha256" ] && manifest "$1" | cmp -s - "$1/artifacts.sha256"
}
fetch_checked() {
  local url="$1" file="$2" sum="$3"
  if [ ! -s "$file" ]; then
    curl -fsSL --retry 3 "$url" -o "$file.part"
    [ "$(digest < "$file.part")" = "$sum" ] || { echo "Unexpected download checksum" >&2; return 1; }
    mv "$file.part" "$file"
  fi
  [ "$(digest < "$file")" = "$sum" ] || { echo "Wrong cached file: $file" >&2; return 1; }
}
