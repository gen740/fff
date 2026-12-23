# fff — Faster Fast Float

A header-only, correctly rounded, high-performance number parser and formatter for C and C++, with hand-tuned assembly kernels.

[Documentation](https://gen740.github.io/fff/) · [Parsing benchmarks](https://gen740.github.io/fff/benchmarks/) · [Formatting benchmarks](https://gen740.github.io/fff/benchmarks/format.html) · [Parsing summary CSV](docs/benchmarks/histograms.csv)

C11 and C++20 share the same decimal scanner and IEEE 754 converter. Copy the entire [include/fff](include/fff) directory, including `detail/`, and put its parent on the include path. All runtime paths, constant evaluation, special values and exact rounding use code in that directory. The library needs no padding, locale setup or heap allocation. For targets without libc or a C++ standard library, see [freestanding builds](#freestanding-builds).

## C11

```c
#include <fff/fff_c.h>

int main(void) {
    const char text[] = "-12345e-2,more";
    double value;
    fff_result r = fff_from_chars_f64(text, text + sizeof text - 1, &value);
    return r.ec == 0 && r.ptr == text + 9 && value == -123.45 ? 0 : 1;
}
```

Compile directly with `cc -std=c11 -O3 -Iinclude example.c`. The suffixes are f64, f32, i64, u64, i32 and u32. Integer functions default to decimal. Append `_base` and pass the base as the fourth argument to select 2–36. Pass a valid half-open range and an output pointer. Input can end without a NUL byte. The returned ptr points to the first unconsumed character. The `ec` field is zero for success, `FFF_EINVAL` for invalid syntax or `FFF_ERANGE` for range errors. Invalid syntax and integer overflow leave the output unchanged. Floating overflow and underflow to zero store signed infinity and signed zero respectively.

## C++20

```cpp
#include <fff/fff.h>

int main() {
    constexpr char text[] = "-12345e-2,more";
    double value{};
    auto r = fff::from_chars(text, text + sizeof(text) - 1, value);
    return r && r.ptr == text + 9 && value == -123.45 ? 0 : 1;
}
```

## Writing numbers

```cpp
char buf[32];
auto r = fff::to_chars(buf, buf + sizeof buf, -12.375);
if (r) {
    std::string_view field(buf, r.ptr);  // "-12.375"
}
```

Use `<fff/fff.h>` and `<string_view>`. In C11, use `fff_to_result r = fff_to_chars_f64(buf, buf + sizeof buf, -12.375);` and check `r.ec == 0`. The other suffixes are f32, i32, u32, i64 and u64. Integer writers accept base 2–36 as an optional fourth argument in C++ or via the C functions ending in `_base`. An invalid base reports `fff::errc::invalid_argument` in C++ or `FFF_EINVAL` in C and leaves the pointer at the start.

The writer returns the end of the output without appending a NUL. Insufficient space leaves the buffer unchanged and returns the supplied end with `fff::errc::value_too_large` in C++ or `FFF_EOVERFLOW` in C. Float and double support shortest round-trip output, signed zero, inf and nan. NaN payloads are discarded. Precision and explicit floating-point format options are outside this initial API. See the [algorithm and measurements](results/format/README.md).

The ordinary `to_chars` functions in C and C++ preserve every byte in `[r.ptr, last)`. On little-endian targets, supplying at least 19 bytes for float or 27 for double enables block writes. Smaller buffers work when the result fits.

### Appending with to_chars_overwrite

Use `fff::to_chars_overwrite` when the remaining buffer is scratch space. On success it produces the same text and end pointer as `to_chars` and may change any byte in `[r.ptr, last)`. Only publish the bytes before `r.ptr`. Both APIs stay within `[first, last)` and leave the buffer unchanged on failure.

```cpp
char buf[64];
char* end = buf + sizeof buf;
auto a = fff::to_chars_overwrite(buf, end, 1.25);
if (a && a.ptr != end) {
    *a.ptr = ',';
    auto b = fff::to_chars_overwrite(a.ptr + 1, end, 42);
    if (b) {
        std::string_view row(buf, b.ptr);  // "1.25,42"
    }
}
```

The C11 functions use the same suffixes, for example `fff_to_chars_overwrite_f64(buf, end, 1.25)` and `fff_to_chars_overwrite_u32_base(buf, end, 255, 16)`. Both APIs support exact-fit buffers and require no padding. [Compare both writers](https://gen740.github.io/fff/benchmarks/format.html#gain-arm64-double-mixed-pairs) or inspect the [paired measurements](results/format/README.md#to_chars_overwrite).

The earlier [register allocation study](results/format/registers/README.md) compares the intrinsic and inline assembly writers on Apple Silicon and Intel. Use `FFF_INTRINSICS` to disable hand-written assembly.


## Interface

* `fff::from_chars(first, last, value[, format])` supports IEEE binary32 and binary64. `chars_format` includes general, fixed, scientific, json, json_or_infnan, fortran, no_infnan, allow_leading_plus and skip_white_space. `hex` accepts a hexadecimal significand with an optional binary exponent, for example `1.8p1` without a leading `0x`. The `javascript` and `javascript_sloppy` modes allow `.5` and `5.`. Sloppy mode accepts leading-zero decimals such as `08` and reports legacy octal strings such as `077` as invalid. JSON rejects leading plus on numeric values even with `allow_leading_plus`.
* `fff::from_chars(first, last, integer[, base])` supports built-in integer types through 64 bits, including bool for 0 and 1 and bases 2–36. Unsigned targets reject a minus. Integer overflow leaves the destination unchanged and consumes the valid digit sequence.
* `fff::from_chars_advanced(first, last, value, options)` accepts `parse_options_t<C>(format, decimal_point, base)`. The narrow aliases are `parse_options` and `from_chars_result`. Input can also be char8_t, char16_t, char32_t or wchar_t. The recognized syntax uses ASCII code points plus the configured point.
* `fff::integer_times_pow10<T>(mantissa, exponent)` scales signed or unsigned integers through 64 bits directly, defaulting to double. The two-stage API exposes `parse_number_string<Json>` and `from_chars_advanced(parsed, value)`. Keep the original input alive for the borrowed digit spans, and pass a valid parsed token with spans stored for long numbers.
* The C++ conversion functions are constexpr and noexcept. Results expose ptr, ec and explicit conversion to bool. Invalid input leaves the destination unchanged. Floating overflow or underflow to zero reports result_out_of_range and assigns signed infinity or signed zero. Build with ordinary IEEE semantics and consistent feature macros across translation units.

### C++ source compatibility

To compile existing code that includes `<fast_float/fast_float.h>`, add `-Icompat -Iinclude` ahead of any installed fast_float headers. The optional [shim](compat/fast_float/fast_float.h) aliases the namespace to fff. Use this mode only when replacing the other library. Use `<fff/fff.h>` and the `fff` namespace to use both parsers in the same program. [Tests](tests/compat.cpp) exercise this include path without the reference implementation. Compatibility targets the C++20 number conversion interfaces of fast_float 9.0.1 on binary32, binary64 and built-in integers through 64 bits. No ABI compatibility, private implementation helpers or C++23 extended floating types are assumed.

### Performance hints

The floating-point overloads of both range APIs accept any combination of the following compile-time hints. Pass `performance_hints::none` or omit the template argument for the ordinary behavior.

| Hint | When to use it |
|---|---|
| `unpredictable_sign` | Signs are irregular. The parser handles the sign with masks. |
| `assume_round_to_nearest` | The caller guarantees round-to-nearest, ties-to-even for every call. This permits skipping the hardware rounding mode check. Other rounding modes can produce wrong results with this hint. |
| `short_numbers` | Ranges usually contain a complete, variable-shape decimal token of 1–8 bytes, including the sign and decimal point. |


Combine hints with bitwise OR.

```cpp
using H = fff::performance_hints;
constexpr auto hint = H::short_numbers | H::unpredictable_sign;
const char text[] = "-12.375";
double value;
auto r = fff::from_chars<hint>(text, text + sizeof(text) - 1, value);
```

`fff::from_chars_advanced<hint>` accepts the same options as its ordinary overload. The [short path](include/fff/detail/parse/short.h) handles `char`, a period as the decimal point, and `general` or `fixed` format on supported little-endian builds in round-to-nearest mode. The sign and point count towards the eight bytes. Other inputs, including exponents and partial matches, use the ordinary parser with the same result and bounds. Constant evaluation and `performance_hints::none` also use the ordinary parser.

Prefer the ordinary overload for predictable fixed-width doubles or when `last` points to the end of a longer stream. See the [paired measurements](results/short_numbers/README.md) for speedups and regressions. The [hint matrix](docs/benchmarks/index.html) compares all eight combinations on mixed and short-biased inputs. Open the HTML locally and use the controls above the plots or select a table cell to inspect a distribution. The [measurement notes](results/hints/README.md) link to the archived timings.

## Implementation

Include [fff_c.h](include/fff/fff_c.h) for C11 or [fff.h](include/fff/fff.h) for C++20. These headers load the internal files in dependency order. Both APIs share the [parser](include/fff/detail/parse/), [formatter](include/fff/detail/format/) and [generated tables](include/fff/detail/tables/). The [C++ API](include/fff/detail/cpp/) calls the shared core directly from its typed overloads. It also implements two-stage parsing with `parse_number_string` and direct decimal scaling with `integer_times_pow10`.

[The scanner](include/fff/detail/parse/decimal.h) consumes a numeric prefix once. A 16-byte window detects stops and compacts digits on NEON, SSSE3 or Wasm SIMD128. Bounded byte loads, overlapping loads or masked loads handle shorter spans. A [SWAR variant](include/fff/detail/parse/swar.h) and portable scalar code cover other configurations. The decimal continuation carries the accumulated mantissa and position, appends up to four digits at once and skips runs beyond 19 significant digits. Exponents and the position of the decimal point contribute to one scale.

On Apple Silicon and Intel targets tuned for Clang, a decimal with a point in the first window can finish directly from the last four bytes. See the [16–19 digit and mixed-input measurements](results/decimal/README.md) for the speed and code size tradeoffs.

[The binary converter](include/fff/detail/parse/binary.h) uses a lower bound on a normalized product in the Eisel–Lemire family. [The generator](tools/powers.py) computes the 651 multipliers using Python integers and verifies every binary exponent. No upstream tables are needed. The high product is sufficient except near a midpoint. In normalized high-word units the low product and table truncation contribute less than two units of error. A skipped tail adds less than 16 because the retained significand has 19 digits. Only one rounding midpoint can intersect that interval. A low-word test resolves some close cases. The remaining cases compare the original digits with that midpoint in base 10⁹, including the subnormal interval and ties to even. This rare comparison revisits digits, without restarting the parser. It uses 88 fixed 32-bit blocks. Exact small operands also permit a single hardware division in nearest mode.

Apple Clang on AArch64 with dot product uses [hand-scheduled masks](include/fff/detail/parse/arm64.h) for both float and double, NEON digit reduction, a 64-byte NEON tail and a [dedicated integer scanner](include/fff/detail/parse/integer_prefix.h). Signed 64-bit decimal uses a NEON mask with SWAR for a complete window. Other integer widths and Wasm use the new SWAR integer prefix. The [mixed-input study](results/mixed/README.md) covers the combined point and exponent mask and the earlier [assembly study](ASSEMBLY.md) covers the point mask alone.

On x86-64 with AVX2 and Core i7 or Skylake tuning, Clang uses [16-byte and 32-byte windows](results/intel-mid/README.md) for signed 64-bit decimals and a [32-byte window](results/intel-int64/README.md) for unsigned values. Two hand-written `vpinsrw` instructions load the suffix for signed spans of 2–16 bytes. The floating-point scanner reuses this window for 2–15 bytes. GCC uses the wider window for unsigned 64-bit decimal and the [16-byte scanner](results/intel-integers/README.md) for signed input. Both compilers use intrinsics to combine the digits and retain the 16-byte path for smaller integers. Generic x86-64 and AMD builds retain their existing scanner. The portable fallback uses SWAR on known little-endian targets and a scalar scan elsewhere. The [initial C11 kernel study](KERNELS.md) compares partial and complete inline assembly against matched intrinsics. [Earlier results](RESULTS.md) predate the C port.

### Build options

The [dispatcher](include/fff/detail/config.h) uses the compiler target and feature macros. Set the target flags for the machines that will run the binary. The library performs no runtime CPU detection. Use the same options in all translation units.

| Option | Purpose |
|---|---|
| `FFF_NO_STD` | Freestanding C11 or C++20 with compiler headers only |
| `FFF_PURE_C` | Portable SWAR and 32-bit product limbs, without SIMD headers or inline assembly |
| `FFF_NO_BUILTINS` | Portable bit counts |
| `FFF_INTRINSICS` | Disable handwritten assembly while retaining target intrinsics |
| `FFF_PORTABLE` | Bypass target-specific tuning while retaining the general SIMD scanner |
| `FFF_SWAR` | Scan packed 64-bit words, also the default on scalar Wasm |
| `FFF_DISABLE_SIMD` | Use the scalar decimal scanner |

Copy only `include/fff/` for distribution. Historical compiler switches for forcing individual kernels have moved to the [benchmark experiments](bench/experiments/README.md). That guide links each selection to the measurements and shows how to rebuild the comparisons.

### Freestanding builds

Define `FFF_NO_STD` before including either public header, consistently across all translation units. The parser and writer keep their usual APIs, including C++ constant evaluation and performance hints. You can combine this option with `FFF_PURE_C` to use the portable kernels. To compile with only Clang's own system headers, use the following flags.

```sh
headers="$(clang -print-resource-dir)/include"
clang -std=c11 -O3 -ffreestanding -nostdinc -isystem "$headers" \
  -DFFF_NO_STD -Iinclude -c example.c
clang++ -std=c++20 -O3 -ffreestanding -fno-exceptions -fno-rtti \
  -nostdinc -isystem "$headers" -DFFF_NO_STD -Iinclude -c example.cpp
```

In C++, check the result as a boolean or compare `r.ec` with `fff::errc::invalid_argument`, `fff::errc::result_out_of_range` or `fff::errc::value_too_large`. In hosted builds `fff::errc` aliases `std::errc`. In C, use zero for success and `FFF_EINVAL`, `FFF_ERANGE` or `FFF_EOVERFLOW` for errors. In hosted builds those constants match `EINVAL`, `ERANGE` and `EOVERFLOW` respectively.

Clang supplies `float.h`, `stdbool.h`, `stddef.h`, `stdint.h` and any target intrinsic headers. No libc or C++ library headers are needed. Toolchains can still emit runtime calls for operations such as stack protection or wide arithmetic. Check the linked image for your target. The standalone tests use `-fno-stack-protector` to exclude the compiler's stack guard runtime from this check.

The [freestanding test](bench/check-freestanding.sh) restricts include paths to the compiler headers and fff, checks native objects for undefined symbols and runs both language versions. The optional cross checks use LLD for bare ARM64 and x86-64 links and Wasmtime for scalar and SIMD execution.

```sh
sh bench/check-freestanding.sh
# With ld.lld, wasm-ld, Wasmtime and a Clang supporting wasm32
ELF=1 WASM_CC=clang sh bench/check-freestanding.sh
```

## Inspect fuzz inputs

```sh
./fuzz --seed 740 --count 10
./fuzz --type int64 --seed 740 --skip 253 --count 1 --stages
./fuzz --type int64 --count 1000 --length 1 --filter whole
./fuzz --type double --hint short_numbers,unpredictable_sign --seed 740 --count 20
./fuzz --type float --seed 740 --count 20 --to-chars
```

With `--type`, the CLI and the timing driver use the same [type-specific generator](bench/fuzz_corpus.h). Replay by type and seed. Ordinary integers sample digit counts uniformly through the maximum width of the type, resampling out-of-range digits at that width. Unsigned inputs omit the minus sign. The float and double mantissas have 1–9 and 1–17 digits respectively. Exponents account for the point position. A single non-digit can interrupt an ordinary input.

For `--type float` and `--type double`, `--hint` takes a comma-separated list of hint names. The sign and rounding hints retain the same input sequence. The short profile targets 95% complete decimal tokens of at most eight bytes, with at most 10% exceptions in any prefix before filtering. The exceptions are longer tokens and partial inputs. The benchmark checks actual parser results and sign balance before timing.

On the ordinary performance corpus, range errors target 5% of generated inputs with a hard ceiling of 10% of each prefix starting at index zero. Fixed-format double has no intentional range errors. The cap applies before skipping or filtering. The timing driver checks the observed fraction before timing. See the [seed-740 counts](results/typed-cases.csv).

Without `--type`, the CLI still shows the broader [correctness corpus](tests/fuzz_inputs.h), with lengths from 0 to 64 bytes. Long runs of 2,048 nines stay in the [correctness test](tests/fuzz.cpp) only.

The executable builds on first use with a C++20 compiler. Each line shows the actual input in quotes. A `\xHH` escape represents one byte. Use `--full` for long inputs or `--skip 7 --raw` for one unescaped string without a newline. The seed selects the input sequence. Type labels describe full consumption (whole), successful prefix conversion (partial), invalid syntax (invalid) or a range error (range). The count applies before filtering. See `./fuzz --help` and the [input distribution and integer measurements](results/integers/README.md).

## Time the values read by from_chars

Use `--to-chars` to see the text written for each successful parse, including partial inputs. For example, `"-13@5674"` yields `"-13"`. The parser can round the value, so the output can differ from the original digits. Failed parses are marked `skipped`. The writer receives the parsed value and a writable buffer. Only the write loop is timed.

```sh
sh bench/format_fuzz.sh native
python3 bench/format_histograms.py build/format-fuzz/*.csv.gz
```

The first command fetches the benchmark dependency Żmij v1.2 if needed. Set `ZMIJ_DIR` to an existing checkout. Use `SEED=42 OUT=build/seed42` to measure another stream. See the [offline histograms](docs/benchmarks/format.html) and [method and results](results/format/README.md).

## Independent correctness checks

Run from the root. Supply ARCH=-march=native on Linux x86-64, ARCH=-mcpu=native on Apple Silicon. The historical assembly comparisons require Apple Silicon with dot product or x86-64 with AVX2 and BMI1. The core script builds with no benchmark include paths.

```sh
export CC=clang CXX=clang++ ARCH=-mcpu=native
sh bench/check-c.sh
sh bench/check-core.sh
sh bench/verify.sh
sh bench/sanitize.sh
# Where Clang supplies libFuzzer
FUZZER=1 sh bench/sanitize.sh
# MPFR development headers and library on the compiler search path
python3 tests/midpoints.py > build/midpoints.txt
$CXX -O3 -std=c++20 $ARCH -Iinclude tests/mpfr.cpp -lmpfr -lgmp -o build/mpfr
build/mpfr 200000 build/midpoints.txt
# Regenerate the small normalized table
python3 tools/powers.py
python3 tools/format_powers.py
python3 tools/shuffle.py
```

## Benchmarks

The [interactive histograms](https://gen740.github.io/fff/benchmarks/) compare two C++ APIs across ARM64, x86_64, Wasmtime SIMD and Wasmtime SWAR. Select `int32`, `uint32`, `int64` or `uint64` for base 10, or `float` and `double` for the eight hint combinations. Time starts at 0 ns. In the speedup plot, 1× means equal time. Rebuild the HTML and [summary CSV](docs/benchmarks/histograms.csv) from the archives with `python3 bench/hint_histograms.py`.

For Wasm SIMD128 builds the initial float scan uses SWAR, while double keeps its vector scan. The [order experiment](results/wasm-order/README.md) explains the change.

Run `sh bench/hint_matrix.sh native compatibility` for the native timing matrix and differential API checks, or `sh bench/hint_matrix.sh wasmtime-simd wasmtime-swar` with Emscripten and Wasmtime installed. Set `OUT=build/my-hints` to preserve the [saved measurements](results/hints/README.md).

[Seed-740 fuzz timing histograms](results/fuzz/README.md) cover 1,000,000 random inputs with fast_float 9.0.1 and fff. Replay the archived fixed-suffix inputs with `CXXFLAGS=-DFFF_FUZZ_LEGACY sh bench/fuzz_times.sh`.

[fast_float 9.0.1](https://github.com/fastfloat/fast_float/releases/tag/v9.0.1) and [8.0.2](https://github.com/fastfloat/fast_float/releases/tag/v8.0.2) live exclusively in [bench/reference](bench/reference) with their original licenses. Only benchmark and compatibility comparisons include the reference headers. It checks equivalent work before measurement. Core tests use MPFR, libc, integer charconv, round trips and explicit expected values.

```sh
export CXX=clang++ ARCH=-mcpu=native
# Optional native data file. Omit the last argument to skip it.
python3 bench/geo.py natural-earth.json > build/geo.txt
sh bench/suite.sh apple build/geo.txt
# Example for Linux
CXX=g++ ARCH=-march=native PIN='taskset -c 2' sh bench/suite.sh intel-gcc
# Generate and measure mask and reduction combinations
python3 bench/search.py search
sh bench/tune.sh tune
sh bench/sign.sh sign
# On AVX x86-64
sh bench/xor.sh sign
# Emscripten and Wasmtime on PATH, Chrome executable in CHROME
sh bench/wasm.sh
sh bench/wasm-tune.sh
python3 bench/chrome.py "$CHROME"
python3 bench/chrome.py "$CHROME" limbs fused packed
# Regenerate statistics and SVGs from the included raw data
python3 bench/report.py
```

The native scripts write build/TARGET/VARIANT.csv. Wasm writes build/ENGINE-VARIANT.csv. Use results/independent/TARGET-VARIANT.csv for native runs and results/independent/wasm-ENGINE-VARIANT.csv for Wasm. The range audit in bench/bench.cpp uses FFF_FLOAT and FFF_RANGE_AUDIT, with stderr redirected to results/independent/ranges.csv. It counts out-of-range inputs for checksum normalization. Use the fixed corpus and run counts when replacing individual results. The previous prototype measurements outside results/independent are historical.
