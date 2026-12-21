#!/bin/sh
set -eu
experiments=$(sh bench/experiments/headers.sh "build/trials/run")
# Run from the project root. Optional input contains one decimal per line.
cxx=${CXX:-c++}
arch=${ARCH:--march=native}
mkdir -p build
for variant in intrinsic assembly baseline; do
  case $variant in
    intrinsic) flag="$arch -DFFF_INTRINSICS" ;;
    assembly) flag="$arch -DFFF_EXPERIMENTAL_ASM" ;;
    baseline) flag=-march=x86-64 ;;
  esac
  if [ "$variant" = baseline ] && [ "$(uname -m)" != x86_64 ]; then continue; fi
  echo "$cxx $flag" >&2
  for src in tests/api tests/fuzz bench/bench; do
    $cxx -std=c++20 -I"$experiments" -O3 $flag "$src.cpp" -o "build/${src##*/}"
  done
  build/api
  build/fuzz 1000000
  build/bench 9 "$@" > "build/$variant.csv"
done
