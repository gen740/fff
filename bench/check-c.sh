#!/bin/sh
set -eu
mkdir -p build
sh bench/check-stops.sh
check() {
  headers=$1
  shift
  echo "C11 $headers $*"
  ${CC:-cc} -std=c11 -Wall -Wextra -Werror -pedantic-errors -O3 -I"$headers" ${ARCH:-} "$@" tests/c_api.c -o build/check-c
  build/check-c
  ${CXX:-c++} -std=c++20 -O3 -I"$headers" ${ARCH:-} "$@" tests/guard.cpp -o build/check-c-guard
  build/check-c-guard
}

check include
check include -DFFF_PURE_C
check include -DFFF_PURE_C -DFFF_NO_BUILTINS
check include -DFFF_INTRINSICS
check include -DFFF_PORTABLE
check include -DFFF_SWAR
check include -DFFF_DISABLE_SIMD

experiments=$(sh bench/experiments/headers.sh build/trials/check-c)
check "$experiments" -DFFF_ASM
check "$experiments" -DFFF_WHOLE -DFFF_MASK -DFFF_FUSED -DFFF_BLOCK64
check "$experiments" -DFFF_MASK
check "$experiments" -DFFF_STOPS=2
check "$experiments" -DFFF_BLOCK64 -DFFF_BLOCK_ASM
