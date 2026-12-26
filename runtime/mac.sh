# Disable debug information to reduce temporary build size.
export CFLAGS=-g0 CXXFLAGS=-g0
./configure "${options[@]}"
make -j"${JOBS:-$(sysctl -n hw.ncpu)}"
finish() { cp out/Release/node "$to/node"; "$to/node" -v; }
