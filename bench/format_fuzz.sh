#!/bin/sh
# From the project root. SEED controls the exact ./fuzz input stream.
set -eu
src=${ZMIJ_DIR:-build/zmij/src}
. ./bench/zmij_source.sh
case "${OVERWRITE:-0}" in
  0) out=${OUT:-build/format-fuzz}; extra= ;;
  1) out=${OUT:-build/format-overwrite}; extra=-DFFF_BENCH_OVERWRITE ;;
  *) echo "Expected OVERWRITE=0 or 1" >&2; exit 2 ;;
esac
mkdir -p "$out"
if [ "$#" -eq 0 ]; then set -- native; fi
for target in "$@"; do
  name=$target
  case "$target" in
    native)
      name=$(uname -m)
      cxx=${CXX:-clang++}
      arch=${ARCH:--march=native}
      if [ "$name" = arm64 ]; then arch=${ARCH:--mcpu=native}; fi
      ;;
    wasmtime-simd|wasmtime-swar)
      cxx=em++
      arch="-sINITIAL_MEMORY=67108864"
      if [ "$target" = wasmtime-simd ]; then
        arch="$arch -msimd128"
      else
        arch="$arch -DFFF_SWAR"
      fi
      ;;
    *) echo "Expected native, wasmtime-simd or wasmtime-swar" >&2; exit 2 ;;
  esac
  case "${SINGLE_TU:-0}" in
    0) impl="$src/zmij.cc" ;;
    1) impl=-DFFF_ZMIJ_SINGLE_TU; name="$name-one" ;;
    *) exit 2 ;;
  esac
  bin="$out/$name"
  if [ "$target" != native ]; then bin="$bin.wasm"; fi
  "$cxx" -std=c++20 -O3 -DNDEBUG $arch $extra -Iinclude -I"$src" bench/format_fuzz.cpp "$impl" -o "$bin"
  if [ "$target" = native ]; then
    ${AFFINITY:-} "$bin" "${SEED:-740}" > "$out/$name.csv"
  else
    wasmtime -C cache=n "$bin" "${SEED:-740}" > "$out/$name.csv"
  fi
  gzip -cn "$out/$name.csv" > "$out/$name.csv.gz"
done
