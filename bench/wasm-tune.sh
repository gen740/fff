#!/bin/sh
set -eu
experiments=$(sh bench/experiments/headers.sh "build/trials/wasm-tune")
mkdir -p build
for v in limbs fused packed; do
 case $v in
 limbs) opts="-DFFF_LIMBS -DFFF_ROUNDTRIP";;
 fused) opts="-DFFF_LIMBS -DFFF_FUSED -DFFF_ROUNDTRIP";;
 packed) opts="-DFFF_PACKED_INT -DFFF_INT";;
 esac
 em++ -std=c++20 -I"$experiments" -O3 -msimd128 -sINITIAL_MEMORY=134217728 $opts bench/bench.cpp -o build/bench-$v.wasm
 wasmtime -C cache=n build/bench-$v.wasm 9 > build/wasmtime-$v.csv
done
