#!/bin/sh
set -eu
dir=build/"$1"
shift
experiments=$(sh bench/experiments/headers.sh "$dir")
for v in ${SUITES:-double float int uint}; do
 case "$v" in
 double) type=-DFFF_ROUNDTRIP ;;
 float) type="-DFFF_ROUNDTRIP -DFFF_FLOAT" ;;
 int) type=-DFFF_INT ;;
 uint) type=-DFFF_UINT ;;
 esac
 objects=""
 kernels="pure intrin assembly mask stops block blockasm matched tuned"
 if [ "$v" = double ]; then kernels="$kernels whole"; fi
 for k in $kernels; do
 headers=$experiments
 case $k in
 whole) opt="-DFFF_WHOLE -DFFF_MASK -DFFF_FUSED -DFFF_BLOCK64" ;;
 pure) opt=-DFFF_PURE_C ;;
 intrin) opt=-DFFF_INTRINSICS ;;
 assembly) opt=-DFFF_ASM ;;
 mask) opt=-DFFF_MASK ;;
 stops) opt=-DFFF_STOPS=2 ;;
 block) opt=-DFFF_BLOCK64 ;;
 blockasm) opt="-DFFF_BLOCK64 -DFFF_BLOCK_ASM" ;;
 matched) opt="-DFFF_MASK -DFFF_BLOCK64 -DFFF_FUSED" ;;
 tuned) opt="${TUNED:-}"
        if [ -z "$opt" ]; then headers=include; fi ;;
 esac
 obj="$dir/$v-$k.o"
 $CC -std=c11 -O3 -I"$headers" $ARCH $type $opt -DKERNEL=$k -c bench/kernel.c -o "$obj"
 objects="$objects $obj"
 done
 $CXX -std=c++20 -O3 -Iinclude $ARCH $type -DFFF_C_BENCH bench/bench.cpp $objects -o "$dir/$v"
 ${PIN:-} "$dir/$v" "${ROUNDS:-9}" "$@" > "$dir/$v.csv"
done
