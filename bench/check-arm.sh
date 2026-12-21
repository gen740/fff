#!/bin/sh
# AArch64 with dot product. Use a fresh executable for each compile-time path.
set -eu
experiments=$(sh bench/experiments/headers.sh "build/trials/check-arm")
mkdir -p build
cc=${CC:-clang}
cxx=${CXX:-clang++}
flags="-mcpu=native -O3"
for opt in "" "-DFFF_MASK -DFFF_FIRST_DOT -DFFF_PLANES" "-DFFF_NIBBLE" $(seq 1 13); do
 case "$opt" in [0-9]*) opt="-DFFF_STOPS=$opt" ;; esac
 headers=include
 if [ -n "$opt" ]; then headers=$experiments; fi
 $cc -std=c11 $flags -I"$headers" -Wall -Wextra -Werror $opt tests/masks.c -o build/check-mask
 build/check-mask
done
for opt in "" "-DFFF_WEIGHTED=1" "-DFFF_WEIGHTED=2" "-DFFF_WEIGHTED=3" "-DFFF_WEIGHTED=4" "-DFFF_CHAIN=1" "-DFFF_CHAIN=2" "-DFFF_CHAIN=3" "-DFFF_RUN64=1" "-DFFF_RUN64=2" "-DFFF_RUN64=3" "-DFFF_MASK -DFFF_FIRST_DOT -DFFF_BLOCK64 -DFFF_RUN64=4 -DFFF_OVERLAP -DFFF_PLANES -DFFF_FUSED"; do
 echo "checking ${opt:-default}"
 headers=include
 if [ -n "$opt" ]; then headers=$experiments; fi
 $cc -std=c11 $flags -I"$headers" -Wall -Wextra -Werror -pedantic-errors $opt tests/c_api.c -o build/arm-api
 build/arm-api
 $cxx -std=c++20 $flags -I"$headers" $opt tests/guard.cpp -o build/arm-guard
 build/arm-guard
 $cxx -std=c++20 $flags -I"$headers" $opt tests/fuzz.cpp -o build/arm-fuzz
 build/arm-fuzz "${COUNT:-1000000}"
done
