#!/bin/sh
set -eu
experiments=$(sh bench/experiments/headers.sh "build/trials/wasm")
mkdir -p build
for variant in ${VARIANTS:-simd swar matched hybrid float int uint v8}; do
  headers=include
  flags=-msimd128
  suite=-DFFF_ROUNDTRIP
  case $variant in
    swar) flags="" ;;
    hybrid) headers=$experiments; flags="-msimd128 -DFFF_WASM_HYBRID" ;;
    matched) flags="-msimd128 -DFFF_SWAR" ;;
    float) suite="-DFFF_FLOAT -DFFF_ROUNDTRIP" ;;
    int) suite=-DFFF_INT ;;
    uint) suite=-DFFF_UINT ;;
    v8) suite="-DFFF_COMPARE8 -DFFF_ROUNDTRIP" ;;
  esac
  case $variant in
    simd|swar|matched|hybrid)
     em++ -std=c++20 -O3 -I"$headers" -sINITIAL_MEMORY=134217728 $flags tests/fuzz.cpp -o build/fuzz-$variant.wasm
     wasmtime -C cache=n build/fuzz-$variant.wasm 1000000 ;;
  esac
  em++ -std=c++20 -O3 -I"$headers" -sINITIAL_MEMORY=134217728 $flags $suite bench/bench.cpp -o build/bench-$variant.wasm
  wasmtime -C cache=n build/bench-$variant.wasm 9 > build/wasmtime-$variant.csv
done
