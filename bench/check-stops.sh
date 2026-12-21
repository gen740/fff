#!/bin/sh
# Compile only. The negative cases must fail before any assembly is emitted.
set -eu
cc=${CC:-cc}
case $("$cc" -dumpmachine) in
  x86_64*) target= ;;
  arm64-apple-*|aarch64-apple-*) target="-arch x86_64" ;;
  *) exit 0 ;;
esac
for mode in FFF_STOPS=1 FFF_STOPS=2 FFF_STOPS=10 FFF_EXPERIMENTAL_ASM; do
  compile() {
    "$cc" $target -std=c11 -O3 -Iinclude -D"$mode" -mssse3 "$@" -c tests/c_api.c -o /dev/null
  }
  compile -mavx -mbmi
  for flags in "-mno-avx -mno-bmi" "-mavx -mno-bmi" "-mno-avx -mbmi"; do
    if output=$(compile $flags 2>&1); then
      echo "Unexpected success with $mode $flags" >&2
      exit 1
    fi
    echo "$output" | grep -q "require AVX and BMI1" || { echo "$output" >&2; exit 1; }
  done
done
