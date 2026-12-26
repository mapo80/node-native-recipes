# Compiler and test runtime for the Linux add-on. Debian 12 sets the glibc baseline to 2.36 at most.
# The digest names the multi-platform index. An x64 host gets an x64 image and an arm64 host an arm64 image.
FROM node:26.15.1-bookworm-slim@sha256:91800df00693b328158b9ed5ed77eb28d63afdba500fed37789eed57dc17e214
# perl provides shasum. The second compiler is only useful on an arm64 host.
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates cmake g++ ninja-build perl \
  && if [ "$(dpkg --print-architecture)" = arm64 ]; then apt-get install -y --no-install-recommends g++-x86-64-linux-gnu; fi \
  && rm -rf /var/lib/apt/lists/*
WORKDIR /work
