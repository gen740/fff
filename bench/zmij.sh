#!/bin/sh
# ZMIJ_DIR points to an unmodified checkout of vitaut/zmij v1.2.
set -eu
out=${OUT:-build/zmij}
src=${ZMIJ_DIR:-"$out/src"}
mkdir -p "$out"
. ./bench/zmij_source.sh
set -- -std=c++20 -O3 -DNDEBUG ${ARCH:--march=native} -I"${FFF_INCLUDE:-include}" -I"$src" bench/zmij.cpp
case "${SINGLE_TU:-0}" in
  0) set -- "$@" "$src/zmij.cc" ;;
  1) set -- "$@" -DFFF_ZMIJ_SINGLE_TU ;;
  *) exit 2 ;;
esac
"${CXX:-clang++}" "$@" -o "$out/compare"
${AFFINITY:-} "$out/compare"
