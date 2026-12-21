#!/bin/sh
set -eu
experiments=$(sh bench/experiments/headers.sh "build/trials/sanitize")
mkdir -p build
for opt in "" -DFFF_SWAR -DFFF_STOPS=1; do
  headers=include
  case "$opt" in -DFFF_STOPS=*) headers=$experiments ;; esac
  echo "$opt"
  clang++ -std=c++20 -I"$headers" -O1 -g ${ARCH:--march=native} $opt -fsanitize=address,undefined -fno-sanitize-recover=all tests/fuzz.cpp -o build/san
  build/san 250000
  if [ "${FUZZER:-0}" = 1 ]; then
    clang++ -std=c++20 -I"$headers" -O1 ${ARCH:--march=native} $opt -DFFF_LIBFUZZER -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all tests/fuzz.cpp -o build/libfuzz
    build/libfuzz -runs=500000 -seed=740 >build/fuzzer.log 2>&1
    tail -1 build/fuzzer.log
  fi
done
