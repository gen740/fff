# fff — Faster Fast Float

A C++20 header-only experiment in parsing one decimal at a time. Add `include` to the include path.

```cpp
#include <fff/fff.h>
#include <string_view>

int main() {
  constexpr std::string_view input = "-123.45,more";
  double value = 0;
  auto r = fff::from_chars(input.data(), input.data() + input.size(), value);
  return r.ec == std::errc{} && r.ptr == input.data() + 7 && value == -123.45 ? 0 : 1;
}
```

No padding, allocation, token length hint or batch API is required. Use ordinary IEEE floating-point semantics. Build all translation units with consistent target flags and configuration macros.

## What runs

The custom path handles runtime `char` to `double`, general format, decimal point '.', round to nearest. It needs at least four accessible bytes and a token ending before byte 16. A leading minus is supported. At least one digit precedes the optional point. Two overlapping 4- or 8-byte reads cover short spans. On longer spans a 16-byte read starts at the original pointer. A decimal mantissa of at most 15 digits and its power-of-ten divisor are exact binary64 integers, so only the division rounds.

Other inputs go through bundled [fast_float v8.0.2](https://github.com/fastfloat/fast_float/tree/v8.0.2), including exponents, long tokens, leading points, special values and alternate rounding modes. Float, integers and bases, wide character types, other formats and constant evaluation also use upstream. The wrappers expose `from_chars`, `from_chars_advanced`, `chars_format`, result and options types. The project targets those entry points, without mirroring upstream internals. The vendor directory preserves the [MIT](include/fff/vendor/LICENSE-MIT), [Apache](include/fff/vendor/LICENSE-APACHE) and [Boost](include/fff/vendor/LICENSE-BOOST) licenses. The SWAR digit reduction adapts upstream's eight-digit multiply technique.

| Target | Default | Alternatives |
|---|---|---|
| Little-endian AArch64 NEON | Intrinsics, UDOT when available | Assembly variants require dot product |
| x86-64 AVX2 + BMI1, GNU-style compiler | Full assembly 3 | Intrinsics or partial assembly |
| Other SSSE3 | Intrinsics | SWAR |
| Wasm SIMD128 | Swizzle, 16-bit multiply and dot products | SWAR |
| Scalar Wasm | SWAR | Upstream |
| Other | Upstream | SWAR on little-endian machines |

* `-msimd128 -DFFF_WASM_HYBRID` uses SWAR for spans shorter than 16 bytes and Wasm SIMD for longer spans.
* `-DFFF_SWAR` selects two 64-bit words, per-byte range masks, shifts and packed multiplies. The compiler and fallback may still use target-specific instructions.
* `-DFFF_DISABLE_SIMD` delegates entirely to upstream, which retains its own optimizations.
* `-DFFF_INTRINSICS` bypasses automatic x86 assembly selection. Use this for non-default assembler dialects such as Intel syntax.
* `-DFFF_EXPERIMENTAL_ASM` enables [partial assembly](include/fff/assembly.h). `-DFFF_FULL_ASM=1`, `2` or `3` selects [whole kernels](include/fff/full.h). These use GNU extended asm, AT&T syntax on x86. The wrapper handles format and constexpr dispatch, returns the result struct and invokes upstream on a null pointer.
* `-DFFF_AVX512 -mavx512bw -mavx512vl` enables an experimental masked 128-bit tail load and unsigned comparison to a mask. GCC and Clang compile checks only. Run guard and differential tests on compatible hardware before use.

## Reproduction

Run from this directory. Commands write into ignored `build/`. Save CSV files between compiler runs. The native scripts target the machines below with dot product or AVX2 + BMI1.

```sh
mkdir -p build
export CXX=clang++ ARCH=-mcpu=native
# On x86-64 use ARCH=-march=native and CXX=g++ or clang++.
sh bench/default.sh
sh bench/run.sh
sh bench/full.sh
sh bench/swar.sh
sh bench/lengths.sh
sh bench/sanitize.sh
# With a Clang libFuzzer runtime
FUZZER=1 sh bench/sanitize.sh
# Optional decimal spellings from the Natural Earth JSON benchmark
python3 bench/geo.py natural-earth.json > build/geo.txt
sh bench/default.sh build/geo.txt
```

For the other suites the same optional file applies to run.sh, full.sh and swar.sh. To pin Linux execution, prefix each shell command with `taskset -c 2`. To inspect final binaries use `objdump -dC build/bench3` and `objdump -d build/guard3`. Look for the stream parse loop and the C-linkage probe. For the x86-64 baseline run.sh uses `-march=x86-64`. The SWAR sanitizer check uses `clang++ -std=c++20 -O1 -Iinclude $ARCH -DFFF_SWAR -fsanitize=address,undefined -fno-sanitize-recover=all tests/fuzz.cpp -o build/san && build/san 250000`.

```sh
# Emscripten and Wasmtime on PATH, Python 3 and a Chrome executable
sh bench/wasm.sh
python3 bench/chrome.py "$CHROME"
# Regenerate all tables and SVGs from checked measurements
python3 bench/report.py
```

Chrome runs headless in a fresh temporary profile. A small local WASI adapter supplies arguments, output and a monotonic clock. Both runtimes execute the same standalone modules. Code generation, module startup, data generation, validation and output are outside the timer. No user profile or web server is required.

Results use `results/<target>-<compiler-or-engine>-<variant>.csv`. Native length sweeps use the same naming under `results/lengths/`. Copy the matching build outputs there before regenerating. See [measurements](RESULTS.md), [quartiles and throughput](results/summary.csv), [length sweep](results/lengths.svg), [SWAR sweep](results/lengths-swar.svg) and [full assembly sweep](results/lengths-full.svg).
