# Sourced by the three native examples.
set -euo pipefail
base="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
source "$base/runtime/versions.sh"
source "$base/runtime/cache.sh"
version="v$(cat "$base/.node-version")"
archive="$base/.build/node-api-headers-$NODE_API_HEADERS.tgz"
headers="$base/.build/headers-$NODE_API_HEADERS"
mkdir -p "$headers"
fetch_checked "https://registry.npmjs.org/node-api-headers/-/node-api-headers-$NODE_API_HEADERS.tgz" "$archive" "$HEADERS_SHA256"
tar -xzf "$archive" --strip-components 1 -C "$headers" package/include
inc=(-DNAPI_VERSION=8 "-I$headers/include")
