#!/bin/sh
set -eu
experiments=$(sh bench/experiments/headers.sh "build/trials/xor")
dest=build/$1
mkdir -p "$dest"
for v in xor xorprobe; do
 opts=-DFFF_XOR
 if [ "$v" = xorprobe ]; then opts="$opts -DFFF_PROBE"; fi
 $CXX -O3 -std=c++20 -I"$experiments" $ARCH $opts -DFFF_ROUNDTRIP bench/bench.cpp -o "$dest/$v"
 ${PIN:-} "$dest/$v" 5 > "$dest/$v.csv"
done
