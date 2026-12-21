#!/bin/sh
# Matched Apple Silicon C kernels, separate C++ reference timings and decimal
# fuzz histograms. PREVIOUS_INCLUDE may point to a saved pre-change include/.
set -eu
d=${1:-build/integers}
export ROUNDS=${ROUNDS:-15} ARCH=${ARCH:--mcpu=native} CXX=${CXX:-clang++}
for kind in int uint int32 uint32; do
  out="$d/$kind"
  PHASE=integer PRECISION=$kind python3 bench/schedule.py "$out"
  type=$(printf '%s' "$kind" | tr '[:lower:]' '[:upper:]')
  "$CXX" -std=c++20 -O3 "$ARCH" -Iinclude -DFFF_INT_EXTENDED -DFFF_"$type" \
    bench/bench.cpp -o "$out/cpp"
  "$out/cpp" "$ROUNDS" > "$out/cpp.csv"
  gzip -cn "$out/raw.csv" > "$out/raw.csv.gz"
  gzip -cn "$out/cpp.csv" > "$out/cpp.csv.gz"
done
"$CXX" -std=c++20 -O3 "$ARCH" -Iinclude -DFFF_FUZZ_INTEGERS \
  ${CXXFLAGS:-} bench/fuzz_times.cpp -o "$d/fuzz"
"$d/fuzz" > "$d/times.csv" 2> "$d/cases.csv" || { cat "$d/cases.csv" >&2; exit 1; }
gzip -cn "$d/times.csv" > "$d/times.csv.gz"
python3 bench/fuzz_histogram.py "$d"
if command -v rsvg-convert >/dev/null; then
  rsvg-convert "$d/integer.svg" -o "$d/integer.png"
fi
if [ "${WASM:-0}" = 1 ]; then
  for mode in simd swar; do
    flags=""
    if [ "$mode" = simd ]; then flags=-msimd128; fi
    for variant in previous default; do
      inc=include
      if [ "$variant" = previous ]; then
        if [ -z "${PREVIOUS_INCLUDE:-}" ]; then continue; fi
        inc=$PREVIOUS_INCLUDE
      fi
      out="$d/$mode-$variant"
      mkdir -p "$out"
      em++ -std=c++20 -O3 -I"$inc" -sINITIAL_MEMORY=134217728 $flags \
        -DFFF_INT -DFFF_INT_EXTENDED bench/bench.cpp -o "$out/cpp.wasm"
      wasmtime -C cache=n "$out/cpp.wasm" 5 > "$out/cpp.csv"
      gzip -cn "$out/cpp.csv" > "$out/cpp.csv.gz"
    done
  done
fi
python3 bench/integer_report.py "$d"
