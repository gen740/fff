#!/bin/sh
# Run from the repository root. The public headers never include these files.
set -eu
src=bench/experiments/layout
cxx=${CXX:-clang++}
case $(uname -m) in
  arm64|aarch64) arch=-mcpu=native ;;
  *) arch=-march=native ;;
esac
out=${OUT:-build/layout}
mkdir -p "$out"
if [ -z "${BASE_INCLUDE:-}" ]; then
  git archive 0dc794d1234c2534da62c05ebd05618e7d9aa110 include/fff > "$out/base.tar"
  tar -xf "$out/base.tar" -C "$out"
  BASE_INCLUDE=$out/include
fi
compile() {
  "$cxx" -std=c++20 -O3 -DNDEBUG ${ARCH:-$arch} ${CXXFLAGS:-} "$@"
}
caller() {
  compile -I"$1" -DVARIANT="$2" -Dfff="fff_$2" -Dfff_detail="core_$2" \
    -c "$src/caller.cpp" -o "$out/$3.o"
}
compile -I"$BASE_INCLUDE" -I. -c "$src/pairs.cpp" -o "$out/pairs.o"
caller "$BASE_INCLUDE" before ref
caller "$BASE_INCLUDE" after base
caller "${CANDIDATE_INCLUDE:-include}" after finalist
# Give the two implementations equal turns in each position, even for A/A.
set --
for variant in base finalist; do
  for order in ab ba; do
    if [ "$order" = ab ]; then a=ref; b=$variant; else a=$variant; b=ref; fi
    bin=$out/$variant-$order
    compile "$out/pairs.o" "$out/$a.o" "$out/$b.o" -o "$bin"
    for seed in ${SEEDS:-740 1729}; do
      csv=$bin-$seed.csv
      "$bin" "$seed" "${BATCHES:-1000}" "${PASSES:-8}" > "$csv"
      gzip -f "$csv"
      set -- "$@" "$csv.gz"
    done
  done
done
python3 "$src/summary.py" "$@" > "$out/summary.csv"
echo "$out/summary.csv"
