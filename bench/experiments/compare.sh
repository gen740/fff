#!/bin/sh
# Optional refactoring check. Intentional kernel changes can produce a diff.
set -eu
out=${OUT:-build/compare-headers}
archived=$(sh bench/experiments/headers.sh "$out")
for version in archived public; do
  headers=$archived
  if [ "$version" = public ]; then headers=include; fi
  ${CC:-cc} -std=c11 -O3 ${ARCH:-} -I"$headers" -S bench/experiments/api.c -o "$out/$version.s"
done
cmp "$out/archived.s" "$out/public.s"
