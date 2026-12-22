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
if [ "${BASE_REV:-}" = fast_float ]; then
  # Use fff for the corpus generator only. Each reader gets its own namespace.
  BASE_INCLUDE=include
elif [ -z "${BASE_INCLUDE:-}" ]; then
  git archive "${BASE_REV:-0dc794d1234c2534da62c05ebd05618e7d9aa110}" include/fff > "$out/base.tar"
  tar -xf "$out/base.tar" -C "$out"
  BASE_INCLUDE=$out/include
fi
compile() {
  "$cxx" -std=c++20 -O3 -DNDEBUG ${ARCH:-$arch} ${CXXFLAGS:-} "$@"
}
caller() {
  if [ "${BASE_REV:-}" = fast_float ] && [ "$3" != finalist ]; then
    compile -DBENCH_FAST_FLOAT -DVARIANT="$2" -Dfast_float="fast_float_$2" \
      -c "$src/caller.cpp" -o "$out/$3.o"
    return
  fi
  compile -I"$1" -DVARIANT="$2" -Dfff="fff_$2" -Dfff_detail="core_$2" \
    -c "$src/caller.cpp" -o "$out/$3.o"
}
if [ "${SWEEP_OFFSETS:-0}" = 1 ]; then
  # Align each reader object independently in the ELF text section.
  # The reader functions have different offsets within their objects.
  compile -DBENCH_OFFSETS -I"$BASE_INCLUDE" -I. -c "$src/pairs.cpp" -o "$out/pairs.o"
  variants=
  for a in 0 16 32 48; do
    printf '.text\n.balign 64\n.fill %s,1,0x90\n.section .note.GNU-stack,"",@progbits\n' "$a" > "$out/pad$a.s"
    "$cxx" -c "$out/pad$a.s" -o "$out/pad$a.o"
    for b in 0 16 32 48; do variants="$variants pad$a-$b"; done
  done
else
  compile -I"$BASE_INCLUDE" -I. -c "$src/pairs.cpp" -o "$out/pairs.o"
  caller "$BASE_INCLUDE" after base
  variants="base finalist"
fi
caller "$BASE_INCLUDE" before ref
caller "${CANDIDATE_INCLUDE:-include}" after finalist
# Only the fixed object names above are split. Keep paths quoted.
link_readers() {
  set --
  for obj in $objects; do set -- "$@" "$out/$obj"; done
  compile "$out/pairs.o" "$@" -o "$bin"
}
# Give the two implementations equal turns in each position, even for A/A.
set --
for variant in $variants; do
  case "$variant" in
    pad*) left="${variant%-*}.o ref.o"; right="pad${variant#*-}.o finalist.o" ;;
    *) left=ref.o; right=$variant.o ;;
  esac
  for order in ab ba; do
    if [ "$order" = ab ]; then objects="$left $right"; else objects="$right $left"; fi
    bin=$out/$variant-$order
    link_readers
    for seed in ${SEEDS:-740 1729}; do
      csv=$bin-$seed.csv
      "$bin" "$seed" "${BATCHES:-1000}" "${PASSES:-8}" > "$csv"
      gzip -f "$csv"
      set -- "$@" "$csv.gz"
    done
  done
done
if command -v python3 >/dev/null; then
  python3 "$src/summary.py" "$@" > "$out/summary.csv"
  echo "$out/summary.csv"
else
  echo "Raw measurements saved in $out. Run $src/summary.py on the .csv.gz files with Python 3." >&2
fi
