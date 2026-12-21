#!/bin/sh
set -eu
experiments=$(sh bench/experiments/headers.sh "build/trials/lengths")
mkdir -p build
for variant in intrinsic assembly; do
  flag=-DFFF_INTRINSICS
  if [ "$variant" = assembly ]; then flag=-DFFF_EXPERIMENTAL_ASM; fi
  ${CXX:-c++} -std=c++20 -O3 -I"$experiments" ${ARCH:--march=native} -DFFF_LENGTHS $flag bench/bench.cpp -o build/lengths
  build/lengths 9 > build/lengths-$variant.csv
done
