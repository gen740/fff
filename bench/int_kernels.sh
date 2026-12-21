#!/bin/sh
# Run from the project root on x86-64 with AVX2. Pin the process externally.
set -eu
d=${OUT:-build/int-kernels}
experiments=$(sh bench/experiments/headers.sh "$d")
cxx=${CXX:-clang++}
study=${INT64_STUDY:-0}
compile_variant() {
  name=$1
  shift
  headers=$experiments
  if [ "$name" = selected ]; then headers=include; fi
  # Keep inline definitions in distinct namespaces across translation units.
  set -- -O3 -std=c++20 -march=native -I"$headers" -DFFF_VARIANT="$name" \
    -Dfff=ns_"$name" -Dfff_detail=ns_d_"$name" "$@" \
    bench/int_kernels.cpp
  if [ "${ALIGN:-0}" = 1 ]; then
    "$cxx" "$@" -S -o "$d/$name.s"
  else
    "$cxx" "$@" -c -o "$d/$name.o"
  fi
}
compile_variant avx2 -DFFF_INT_KERNEL=4
compile_variant assembly -DFFF_INT_KERNEL=5
compile_variant selected
if [ "$study" = 1 ]; then
  compile_variant avx2_32 -DFFF_INT_KERNEL=6
  compile_variant asm_32 -DFFF_INT_KERNEL=7
  compile_variant load_32 -DFFF_INT_KERNEL=8
  set -- "$d/avx2.o" "$d/assembly.o" "$d/avx2_32.o" "$d/asm_32.o" \
    "$d/load_32.o" "$d/selected.o"
else
  compile_variant general -DFFF_INT_KERNEL=0
  compile_variant swar -DFFF_INT_KERNEL=1
  set -- "$d/general.o" "$d/swar.o" "$d/avx2.o" "$d/assembly.o" "$d/selected.o"
fi
"$cxx" -O3 -std=c++20 -march=native -Iinclude -DFFF_INT64_STUDY="$study" \
  -c bench/int_kernels.cpp -o "$d/driver.o"
if [ "${ALIGN:-0}" = 1 ]; then
  # On Linux x86-64 align the four functions in each object to the same
  # offset within a cache line. Link order alone can preserve the offset.
  for offset in 0 16 32 48; do
    for obj do
      awk -v offset="$offset" '
        /^_ZL?9parse_intI[lmij]EmPKcPK4Span:/ {
          print ".p2align 6"
          if (offset) print ".skip " offset ", 0x90"
          count++
        }
        { print }
        END { if (count != 4) exit 1 }
      ' "${obj%.o}.s" > "$d/aligned.s"
      "$cxx" -c -march=native "$d/aligned.s" -o "$obj"
    done
    "$cxx" "$d/driver.o" "$@" -o "$d/compare"
    "$d/compare" > "$d/offset-$offset.csv"
    gzip -cn "$d/offset-$offset.csv" > "$d/offset-$offset.csv.gz"
  done
  exit 0
fi
orders="times rotation-1 rotation-2 rotation-3 rotation-4"
if [ "$study" = 1 ]; then orders="$orders rotation-5"; fi
for order in $orders; do
  "$cxx" "$d/driver.o" "$@" -o "$d/compare"
  "$d/compare" > "$d/$order.csv"
  gzip -cn "$d/$order.csv" > "$d/$order.csv.gz"
  if [ "${ROTATE:-0}" != 1 ]; then break; fi
  first=$1
  shift
  set -- "$@" "$first"
done
