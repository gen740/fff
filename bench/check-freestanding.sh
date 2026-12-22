#!/bin/sh
# Run from the repository root. Clang's resource headers are the only system
# headers visible to either language. Only the native test driver is hosted.
set -eu
cc=${CC:-clang}
resource=${RESOURCE_INCLUDE:-$("$cc" -print-resource-dir)/include}
out=build/freestanding
mkdir -p "$out"
printf '%s\n' 'int fff_test(void); int main(void) { return fff_test(); }' > "$out/main.c"

compile() {
  compiler=$1
  shift
  if [ "$lang" = c++ ]; then
    set -- -std=c++20 -fno-exceptions -fno-rtti "$@"
  else
    set -- -std=c11 "$@"
  fi
  "$compiler" -x "$lang" -ffreestanding -fno-stack-protector -nostdinc \
    -isystem "$resource" -Iinclude -DFFF_NO_STD -Wall -Wextra -Werror \
    "$@" -c tests/freestanding.c -o "$out/test.o"
}

native() {
  echo "$lang native $*"
  compile "$cc" "$@"
  symbols=$("${NM:-nm}" -u "$out/test.o")
  if [ -n "$symbols" ]; then
    echo "Unexpected runtime dependencies: $symbols" >&2
    exit 1
  fi
  "$cc" "$out/main.c" "$out/test.o" -o "$out/run"
  "$out/run" || { echo "Failed at line $?" >&2; exit 1; }
}

for lang in c c++; do
  native -O3 ${ARCH:-}
  native -Os -DFFF_PURE_C
  native -O0
  if [ "${ELF:-0}" = 1 ]; then
    for target in 'aarch64-none-elf' 'x86_64-none-elf -march=skylake'; do
      echo "$lang $target"
      compile "$cc" -O3 --target=$target
      ld.lld -e fff_test "$out/test.o" -o "$out/test.elf"
    done
  fi
  if [ -n "${WASM_CC:-}" ]; then
    for flags in '' '-msimd128'; do
      echo "$lang wasm32 $flags"
      compile "$WASM_CC" --target=wasm32-unknown-unknown -O3 $flags
      wasm-ld --no-entry --export=fff_test "$out/test.o" -o "$out/test.wasm"
      line=$(wasmtime -C cache=n --invoke fff_test "$out/test.wasm")
      [ "$line" = 0 ] || { echo "Failed at line $line" >&2; exit 1; }
    done
  fi
done
