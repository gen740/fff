#!/bin/sh
# This build has no access to benchmark headers via an include search path.
set -eu
mkdir -p build
for src in api guard integers independent fuzz format; do
  ${CXX:-c++} -std=c++20 -O3 -Iinclude ${ARCH:-} tests/$src.cpp -o build/core-$src
  build/core-$src
done

# Check drop-in C++ source use without the fast_float reference.
${CXX:-c++} -std=c++20 -O3 -Icompat -Iinclude ${ARCH:-} tests/compat.cpp -o build/core-compat
build/core-compat
