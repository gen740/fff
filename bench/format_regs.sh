#!/bin/sh
# Build each variant against a disposable copy of the headers. Always compile
# the selected implementation directly from include/fff. Assemble the .s files
# again so the listings can be checked against the measured binaries.
set -eu
out=${OUT:-build/format-regs}
mkdir -p "$out/include/fff"
cp include/fff/* "$out/include/fff/"
cp bench/format_variants.h "$out/include/fff/format_kernel.h"
: > "$out/writers.inc"
cxx=${CXX:-clang++}
objects=""
build() {
  name=$1
  shift
  echo "WRITER($name)" >> "$out/writers.inc"
  "$cxx" -std=c++20 -O3 -DNDEBUG ${ARCH:--march=native} -I"$headers" \
    -DFFF_VARIANT="$name" -Dfff_detail="detail_$name" -Dfff="ns_$name" \
    "$@" -S bench/format_regs.cpp -o "$out/$name.s"
  "$cxx" -Qunused-arguments ${ARCH:--march=native} -c "$out/$name.s" -o "$out/$name.o"
  objects="$objects $out/$name.o"
}
headers=include
build selected
build intrin_new -DFFF_INTRINSICS
headers="$out/include"
build intrinsic -DFFF_INTRINSICS
build plain -DFFF_WRITE_TRIAL=0
build fixedreg -DFFF_WRITE_TRIAL=1
build memaddr -DFFF_WRITE_TRIAL=2
build both -DFFF_WRITE_TRIAL=3
build mulhi -DFFF_INTRINSICS -DFFF_WRITE_MULHI
if [ "$(uname -m)" = x86_64 ]; then
  build low -DFFF_INTRINSICS -DFFF_WRITE_LOW -DFFF_WRITE_MULHI
  packed="-DFFF_WRITE_LOW"
else
  packed="-DFFF_WRITE_TBL"
fi
build packed $packed -DFFF_WRITE_TRIAL=22
build packpin $packed -DFFF_WRITE_TRIAL=23
build packhigh $packed -DFFF_WRITE_TRIAL=31
build packzero $packed -DFFF_WRITE_TRIAL=55
"$cxx" -std=c++20 -O3 -DNDEBUG ${ARCH:--march=native} -iquote "$out" \
  bench/format_regs.cpp $objects -o "$out/regs-bench"
${AFFINITY:-} "$out/regs-bench" "${BATCHES:-1000}" "${ROUNDS:-9}"
