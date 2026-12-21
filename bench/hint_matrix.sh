#!/bin/sh
# Run from the project root. Set OUT to keep a separate measurement series.
set -eu
d=build/hint-matrix
out=${OUT:-results/hints}
mkdir -p "$d" "$out"
case "$(uname -m)" in
  x86_64) arch=${ARCH:--march=native} ;;
  *) arch=${ARCH:--mcpu=native} ;;
esac
case "${MATRIX:-all}" in
  all|integers|floats) ;;
  *) echo "MATRIX must be all, integers or floats" >&2; exit 2 ;;
esac

measure() {
  case "$name" in
    wasmtime-*) wasmtime -C cache=n "$d/$name.wasm" "$@" ;;
    *) "$d/native" "$@" ;;
  esac
}

if [ "$#" -eq 0 ]; then set -- native; fi
for target in "$@"; do
  case "$target" in
    native)
      name=$(uname -m)
      ${CXX:-clang++} -std=c++20 -O3 "$arch" -Iinclude bench/hint_matrix.cpp -o "$d/native" ;;
    wasmtime-simd|wasmtime-swar)
      name="$target"
      flags=""
      if [ "$name" = wasmtime-simd ]; then flags=-msimd128; fi
      em++ -std=c++20 -O3 -Iinclude -sINITIAL_MEMORY=134217728 $flags bench/hint_matrix.cpp -o "$d/$name.wasm" ;;
    compatibility)
      ${CXX:-clang++} -std=c++20 -O2 "$arch" -Iinclude bench/compatibility.cpp -o "$d/compat"
      "$d/compat" > "$d/compat.csv"
      gzip -cn "$d/compat.csv" > "$out/compat.csv.gz"
      continue ;;
    *) echo "unknown target $target" >&2; exit 2 ;;
  esac
  if [ "${MATRIX:-all}" != integers ]; then
    measure > "$d/$name.csv" 2> "$d/$name-cases.csv"
    python3 bench/hint_report.py "$d/$name.csv" "$d/$name-cases.csv" "$out/$name"
  fi
  if [ "${MATRIX:-all}" != floats ]; then
    measure --integers > "$d/$name-integers.csv" 2> "$d/$name-integers-cases.csv"
    python3 bench/hint_report.py "$d/$name-integers.csv" "$d/$name-integers-cases.csv" "$out/$name/integers"
  fi
done
