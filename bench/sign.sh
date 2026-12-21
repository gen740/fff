#!/bin/sh
set -eu
experiments=$(sh bench/experiments/headers.sh "build/trials/sign")
dest=build/$1
mkdir -p "$dest"
for v in bits probe; do
 opts=-DFFF_SIGN_BITS
 if [ "$v" = probe ]; then opts="$opts -DFFF_PROBE"; fi
 $CXX -O3 -std=c++20 -I"$experiments" $ARCH $opts -DFFF_ROUNDTRIP bench/bench.cpp -o "$dest/$v"
 ${PIN:-} "$dest/$v" 5 > "$dest/$v.csv"
done
