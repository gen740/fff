#!/bin/sh
set -eu
experiments=$(sh bench/experiments/headers.sh "build/trials/verify")
mkdir -p build
for option in '' -DFFF_DISABLE_SIMD -DFFF_SWAR -DFFF_STOPS=1 -DFFF_STOPS=2; do
  headers=include
  case "$option" in -DFFF_STOPS=*) headers=$experiments ;; esac
  echo "$CXX $option"
  for test in api guard fuzz; do
    $CXX -O3 -std=c++20 -I"$headers" $ARCH $option tests/$test.cpp -o build/check-$test
    build/check-$test
  done
done
