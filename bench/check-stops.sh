#!/bin/sh
# Compile only. The negative cases must fail before any assembly is emitted.
set -eu
experiments=$(sh bench/experiments/headers.sh "build/trials/check-stops")
# Retired flags must never dispatch a public header to a trial kernel.
if grep -En 'FFF_(STOPS|INT_KERNEL|RUN64|WEIGHTED|CHAIN|WHOLE|EXPERIMENTAL_ASM|WRITE_TRIAL|ARM_ORDER|AVX512)' include/fff/*; then
  echo "Experimental kernel selection found in a public header" >&2
  exit 1
fi
cc=${CC:-cc}
case $("$cc" -dumpmachine) in
  x86_64*) target= ;;
  arm64-apple-*|aarch64-apple-*) target="-arch x86_64" ;;
  *) exit 0 ;;
esac
for mode in FFF_STOPS=1 FFF_STOPS=2 FFF_STOPS=10 FFF_EXPERIMENTAL_ASM; do
  compile() {
    "$cc" $target -std=c11 -O3 -I"$experiments" -D"$mode" -mssse3 "$@" -c tests/c_api.c -o /dev/null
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
