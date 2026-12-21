#!/bin/sh
set -eu
dir=build/"$1"
mkdir -p "$dir"
shift
for v in ${SUITES:-double float int uint axes boundary v8 swar}; do
 case $v in
 double) options=-DFFF_ROUNDTRIP ;;
 float) options="-DFFF_ROUNDTRIP -DFFF_FLOAT" ;;
 int) options=-DFFF_INT ;;
 uint) options=-DFFF_UINT ;;
 axes) options=-DFFF_AXES ;;
 boundary) options="-DFFF_BOUNDARY -DFFF_ROUNDTRIP" ;;
 v8) options="-DFFF_COMPARE8 -DFFF_ROUNDTRIP" ;;
 swar) options="-DFFF_SWAR -DFFF_ROUNDTRIP" ;;
 esac
 echo "$CXX $ARCH $options" >&2
 $CXX -O3 -std=c++20 -Iinclude $ARCH $options bench/bench.cpp -o "$dir/$v"
 ${PIN:-} "$dir/$v" 9 "$@" > "$dir/$v.csv"
done
