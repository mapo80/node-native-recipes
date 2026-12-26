#!/usr/bin/env bash
# Extra Linux checks in a temporary container. Run ./example/image/build.sh linux-container first.
#   sanitize  rebuild with address and undefined behaviour sanitizers and run every test
#   bench     rebuild and time both implementations in the container, result in .build/bench/linux
#   x64       on an arm64 host, run the cross-linked x64 library in an x64 Node.js under QEMU user emulation
set -euo pipefail
export LC_ALL=C
root="$(cd "$(dirname "$0")/.." && pwd)"
source "$root/runtime/cache.sh"
image="image-addon-linux:$(digest < "$root/example/image/linux/Dockerfile" | cut -c1-12)"
name="image-addon-check-$$"
# The official Node.js 26.15.1 archive. Update it together with .node-version.
node_x64=382e7f8a496c242fcfa2063d23d7904cb5b0629a6cb059e26548f047511e41ae
case "${1:-}" in sanitize | bench | x64) ;; *) echo 'Usage: ./test/image-linux-more.sh sanitize|bench|x64' >&2; exit 2 ;; esac
docker run --rm -d --name "$name" "$image" sleep infinity >/dev/null
trap 'docker rm -f "$name" >/dev/null 2>&1 || true' EXIT
tar -C "$root" --exclude='._*' --no-xattrs -cf - .node-version runtime example/image test | docker exec -i "$name" tar --no-same-owner -xf - -C /work
if [ "$1" = sanitize ]; then
  docker exec "$name" bash -euc '
    cmake -G Ninja -S example/image -B /tmp/checked -DCMAKE_BUILD_TYPE=Release -DIMAGE_SANITIZE=ON >/dev/null
    cmake --build /tmp/checked
    # Node.js itself is not instrumented. Load the sanitizer first and ignore its own leaks.
    export LD_PRELOAD="$(g++ -print-file-name=libasan.so):$(g++ -print-file-name=libubsan.so)" ASAN_OPTIONS=detect_leaks=0
    node test/image.test.mjs /tmp/checked/image.node'
elif [ "$1" = bench ]; then
  docker exec "$name" ./example/image/build.sh linux
  docker exec "$name" node test/image-bench.mjs out/image/linux/image.node result 'Linux container'
  mkdir -p "$root/.build/bench/linux"
  docker cp -q "$name:/work/result/." "$root/.build/bench/linux/"
else
  file="$root/out/image/linux-x64-cross/image.node"
  test -s "$file"
  docker cp -q "$file" "$name:/work/image.node"
  docker exec -e NODE_LINUX_X64_SHA256="$node_x64" "$name" bash -euc '
    test "$(dpkg --print-architecture)" = arm64
    apt-get update -qq
    DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends qemu-user xz-utils >/dev/null 2>&1
    release="node-v$(cat .node-version)-linux-x64"
    cd /tmp
    node -e "
      fetch(\"https://nodejs.org/dist/v$(cat /work/.node-version)/$release.tar.xz\").then(async r => {
        if (!r.ok) throw Error(r.status);
        require(\"fs\").writeFileSync(\"$release.tar.xz\", Buffer.from(await r.arrayBuffer()));
      });"
    echo "$NODE_LINUX_X64_SHA256  $release.tar.xz" | sha256sum -c -
    tar -xJf "$release.tar.xz" "$release/bin/node"
    cd /work
    run() { qemu-x86_64 -L /usr/x86_64-linux-gnu "/tmp/$release/bin/node" "$@"; }
    run -p "process.arch + \" \" + process.version"
    run test/image.test.mjs image.node'
fi
