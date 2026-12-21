#!/bin/sh
set -eu
experiments=$(sh bench/experiments/headers.sh "build/trials/tune")
mkdir -p build/"$1"
dest=build/$1
shift
for v in base sci stop prod both; do
 case $v in
 base) opts='' ;;
 sci) opts='' ;;
 stop) opts=-DFFF_STOPS=2 ;;
 prod) opts=-DFFF_PRODUCT ;;
 both) opts="-DFFF_STOPS=2 -DFFF_PRODUCT" ;;
 esac
 variant=-DFFF_SCI
 if [ "$v" = base ]; then variant=""; fi
 $CXX -O3 -std=c++20 -I"$experiments" -DFFF_PORTABLE $ARCH $opts ${variant:-} -DFFF_ROUNDTRIP bench/bench.cpp -o "$dest/$v"
 ${PIN:-} "$dest/$v" 5 "$@" > "$dest/$v.csv"
done
