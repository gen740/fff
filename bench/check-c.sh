#!/bin/sh
set -eu
mkdir -p build
sh bench/check-stops.sh
for opts in "" "-DFFF_PURE_C" "-DFFF_PURE_C -DFFF_NO_BUILTINS" "-DFFF_INTRINSICS" "-DFFF_ASM" "-DFFF_WHOLE -DFFF_MASK -DFFF_FUSED -DFFF_BLOCK64" "-DFFF_MASK" "-DFFF_STOPS=2" "-DFFF_BLOCK64 -DFFF_BLOCK_ASM"; do
 echo "C11 $opts"
 ${CC:-cc} -std=c11 -Wall -Wextra -Werror -pedantic-errors -O3 -Iinclude ${ARCH:-} $opts tests/c_api.c -o build/check-c
 build/check-c
 ${CXX:-c++} -std=c++20 -O3 -Iinclude ${ARCH:-} $opts tests/guard.cpp -o build/check-c-guard
 build/check-c-guard
done
