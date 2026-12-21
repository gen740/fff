#!/bin/sh
set -eu
experiments=$(sh bench/experiments/headers.sh "build/trials/default")
mkdir -p build
for opt in '' -DFFF_INTRINSICS -DFFF_EXPERIMENTAL_ASM -DFFF_DISABLE_SIMD; do
  headers=include
  if [ "$opt" = -DFFF_EXPERIMENTAL_ASM ]; then headers=$experiments; fi
  ${CXX:-c++} -std=c++20 -O3 -I"$headers" ${ARCH:--march=native} $opt tests/guard.cpp -o build/guard
  build/guard
done
for src in tests/api tests/fuzz bench/bench; do
  ${CXX:-c++} -std=c++20 -O3 -Iinclude ${ARCH:--march=native} "$src.cpp" -o "build/${src##*/}"
done
build/api
build/fuzz 1000000
build/bench 9 "$@" > build/default.csv
