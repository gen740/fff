#!/bin/sh
set -eu
d=build/fuzzhist
mkdir -p "$d" results/fuzz
${CXX:-clang++} -std=c++20 -O3 ${ARCH:--mcpu=native} -Iinclude ${CXXFLAGS:-} bench/fuzz_times.cpp -o "$d/run"
"$d/run" > "$d/times.csv" 2> "$d/cases.csv" || { cat "$d/cases.csv" >&2; exit 1; }
cp "$d/cases.csv" results/fuzz/
gzip -cn "$d/times.csv" > results/fuzz/times.csv.gz
python3 bench/fuzz_histogram.py
if command -v rsvg-convert >/dev/null; then
 for name in floating integer formats; do
   rsvg-convert "results/fuzz/$name.svg" -o "results/fuzz/$name.png"
 done
fi
