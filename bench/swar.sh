#!/bin/sh
set -eu
mkdir -p build
cxx=${CXX:-c++}
flags="-std=c++20 -Iinclude ${ARCH:--march=native} -DFFF_SWAR"
for src in tests/guard tests/api tests/fuzz bench/bench; do
  $cxx $flags -O3 "$src.cpp" -o "build/${src##*/}-swar"
done
build/guard-swar
build/api-swar
build/fuzz-swar 1000000
build/bench-swar 9 "$@" > build/swar.csv
$cxx $flags -O3 -DFFF_LENGTHS bench/bench.cpp -o build/lengths-swar
build/lengths-swar 9 > build/lengths-swar.csv
