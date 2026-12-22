# Mixed decimal parsing and function placement

We timed the ordinary `fff::from_chars(first, last, value)` overload, without hints. The baseline is [df09fa9](https://github.com/gen740/fff/commit/df09fa9b384269e3728805c7751966df593f6b2c). The candidate includes the complete scanner and conversion changes described below. The times include reading each span and checksumming the value bits, end position and error code.

## Time per conversion

Each time in ns is the median of four run medians. The percentage is the mean of the four median paired changes, each computed from candidate time divided by baseline time on the same batch. Negative means less time. Independent medians can move differently from the paired changes. The [measurements](measurements.csv) include p95, both link orders and the two-copy controls.

| Input | Type | M3 Max before → after | Change | i9-9880H before → after | Change |
|---|---|---:|---:|---:|---:|
| Mixed | float | 16.875 → 11.854 | −29.8% | 24.198 → 14.887 | −38.9% |
| Mixed | double | 15.625 → 11.916 | −23.7% | 23.707 → 17.212 | −26.4% |
| Short | float | 9.33 → 6.90 | −26.1% | 18.94 → 10.33 | −47.8% |
| Short | double | 7.75 → 6.67 | −13.5% | 16.79 → 10.22 | −40.9% |
| Decimal | float | 13.08 → 7.48 | −42.6% | 20.98 → 10.15 | −53.0% |
| Decimal | double | 10.44 → 7.90 | −24.2% | 18.57 → 12.18 | −36.1% |
| Exponent | float | 18.19 → 13.60 | −25.4% | 24.56 → 19.66 | −20.6% |
| Exponent | double | 19.13 → 15.54 | −18.5% | 29.06 → 22.87 | −19.4% |
| 17 digits | float | 7.54 → 7.19 | −4.7% | 17.13 → 15.30 | −11.6% |
| 17 digits | double | 8.33 → 7.19 | −13.9% | 18.16 → 15.34 | −14.8% |
| Shortest round trip | float | 16.98 → 10.40 | −38.7% | 22.54 → 18.79 | −17.3% |
| Shortest round trip | double | 15.77 → 11.62 | −26.4% | 27.39 → 20.38 | −23.0% |
| 96–159 bytes | float | 13.92 → 13.43 | −2.9% | 27.59 → 26.54 | −3.8% |
| 96–159 bytes | double | 15.54 → 14.73 | −5.4% | 30.37 → 28.93 | −4.8% |
| 512–575 bytes | float | 16.60 → 16.44 | +0.5% | 33.79 → 33.08 | −1.2% |
| 512–575 bytes | double | 18.39 → 18.23 | −0.8% | 36.79 → 35.54 | −4.2% |
| 4096–4159 bytes | float | 53.41 → 53.38 | 0.0% | 69.33 → 69.07 | −1.5% |
| 4096–4159 bytes | double | 54.69 → 54.69 | 0.0% | 75.50 → 74.74 | −2.1% |

The input profiles come from the [performance corpus](../../bench/fuzz_corpus.h) and the [paired driver](../../bench/experiments/layout/pairs.cpp). Mixed draws 1–9 or 1–17 digits uniformly, chooses a point position and a sign, adds an exponent to about a quarter of ordinary inputs, and includes deliberate stops and about 5% range cases. Short changes only the input generator. Decimal suppresses exponents and exponent requests them before injecting stops. The 17-digit profile inserts a point after the first digit. Round trips start from random finite IEEE bit patterns and use the platform's shortest `std::to_chars` outside the timer. The standard libraries can choose different spellings.

The long profiles reuse the [previous study's](../layout/README.md) 16 rotating batches. One third of the strings contain an early stop and another third append `e-3`. The byte ranges describe the original bodies. On the M3 Max the 512-byte float profile took 0.5% more time by paired ratio, 0.0% with 64-byte alignment and 2.1% more in a second caller. The 17-digit float control on the Mac also showed appreciable placement sensitivity.

## What changed

* Apple Clang with dot product now uses the [same scheduled assembly](../../include/fff/detail/parse/arm64.h) for both precisions. It overlaps comparisons for digits, a decimal point and E/e. Three packed masks identify the first non-digit, the stop after removing at most one point, and whether that stop introduces an exponent. This removes a dependent byte load from the short return. Full windows continue scanning. The older point-only mask tied intrinsics on float. Adding exponent detection made the combined schedule useful on both types.
* On the measured Intel Clang AVX2 target, the [scanner](../../include/fff/detail/parse/vector.h) uses the signed-integer window for 2–15 bytes. The linked code uses `vpmaskmovd`, two bounded `vpinsrw` loads and `vpshufb`. Clearing the lowest point bit from the stop mask replaces the dependent test of `p[dot]`. An earlier delimiter still wins. A single byte uses its own load.
* The [decimal path](../../include/fff/detail/parse/decimal.h) handles zero to three remaining digits after a full window containing a point by padding an overlapping word on the left. The [exponent scanner](../../include/fff/detail/parse/scan.h) reads the two ends of complete signed suffixes such as `e-7` and `E+123` in parallel. Malformed, unsigned and longer exponents keep the ordinary grammar. General decimals that miss the short conversion go directly to the existing integer-based converter.
* Mach-O text for the four readers and their helpers fell from 12,472 to 11,960 bytes. The corresponding ELF symbol sizes rose from 10,836 to 11,403 bytes. Target selection is unchanged. AMD, GCC, Wasm and portable configurations keep their existing conversion paths.

### Why binary64 division is safe here

For float, a nonempty SIMD prefix must start with a digit after the optional minus. Limit it to 13 bytes including sign and point, exclude exponents and require nearest rounding. Then the integer mantissa is below 10¹³ and the decimal scale has at most 11 fractional places. Both operands are exactly representable in binary64.

For nonzero magnitude `x = m / 10^k`, let `e = floor(log2(x))`. In units of half a binary32 ulp, `x * 2^(24-e)` has a reduced denominator below 2²⁶. If `24-e >= k`, the denominator divides 5ᵏ. Otherwise it is at most `10^k * 2^(e-24) <= m / 2^24`. A non-tie is therefore more than 2⁻²⁶ units from an odd integer midpoint. Rounding to binary64 introduces at most 2⁻²⁹ units of error. Exact midpoints remain exact and the cast to float resolves ties to even. The sign is applied to the bits, including zero.

The bound matters. Rounding `0.50002321600914` or `0.50003781914711` through binary64 would give the wrong neighbor. The [regression test](../../tests/independent.cpp) requires binary32 bits `3f000185` and `3f00027b` respectively. The [midpoint generator](../../tests/midpoints.py) also exercises both sides of rounding boundaries without exponent notation.

## Is this a layout effect?

Each build links the reference and candidate in both orders. A second build links two separately compiled copies of the baseline. In the main runs, all four mixed cases changed by at most 1.8% in those controls. The following rows show mean paired time changes for the actual candidates.

| Caller | M3 Max float | M3 Max double | Intel float | Intel double |
|---|---:|---:|---:|---:|
| Spans, default alignment | −29.8% | −23.7% | −38.9% | −26.4% |
| Spans, 64-byte function alignment | −30.4% | −24.0% | −36.9% | −26.6% |
| Strings, store every result | −30.5% | −23.9% | −42.4% | −31.4% |

For an additional [32 Intel layouts](offsets.csv), we aligned each object at 64 bytes and inserted 0, 16, 32 or 48 bytes before it independently, in both link orders. We verified all 16 pairs of function entry offsets modulo 64 from linked symbols for each type. Float took 37.1–40.8% less time and double took 25.7–30.2% less across the entire sweep. With matched offsets the ranges were 37.1–40.8% and 26.9–30.2%.

The signed 64-bit reader had identical instructions after accounting for addresses. Its main paired result was +9.8% on Intel. That changed to −4.1% with aligned functions and −1.8% in the string caller. The sweep ranged from −19.8% to +25.5%, including −7.0% to +7.7% at matched offsets. Entry alignment alone cannot account for that spread. This study makes no claim of an integer speedup.

## Direct comparison with fast_float 9.0.1

A [separate run](fast_float.csv) used seed 740, the same paired driver, two link orders and the [vendored benchmark reference](../../bench/reference/v9/fast_float/fast_float.h). The library has no dependency on it. Absolute times vary between builds and runs. Compare each row within its own run.

| Input | Type | M3 Max fast_float → fff, ns | Change | Intel fast_float → fff, ns | Change |
|---|---|---:|---:|---:|---:|
| Mixed | float | 22.42 → 12.25 | −45.6% | 31.27 → 14.84 | −52.8% |
| Mixed | double | 25.33 → 12.23 | −51.9% | 35.74 → 17.17 | −51.7% |
| 17 digits | float | 7.44 → 7.35 | −1.1% | 14.43 → 15.30 | +5.2% |
| 17 digits | double | 8.12 → 7.33 | −9.5% | 14.55 → 15.38 | +8.4% |

## Reproduce

Apple M3 Max used Apple Clang 21.0.0 with `-mcpu=native`. Intel Core i9-9880H used Clang 21.1.8 with `-march=native` pinned to CPU 3 on Linux. Both used C++20, `-O3 -DNDEBUG`, separate translation units, no LTO and identical options for the readers. One warm-up pass precedes eight timed passes of 1,000 shuffled batches of 1,000 conversions per seed for the ordinary profiles. Each pair uses the same batch and reverses execution order on the next pass. Each seed and link order yields 8,000 timed pairs per profile. Alignment and string controls use seed 313, six passes and 200 and 180 batches respectively. The offset sweep uses seed 2718 and 300 batches over six passes.

```sh
driver=bench/experiments/layout/run.sh
BASE_REV=df09fa9 OUT=build/mixed-default sh "$driver"
BASE_REV=df09fa9 OUT=build/mixed-aligned SEEDS=313 PASSES=6 BATCHES=200 \
  CXXFLAGS=-falign-functions=64 sh "$driver"
BASE_REV=fast_float OUT=build/mixed-reference SEEDS=740 sh "$driver"

# Linux x86-64 ELF, default compiler alignment
BASE_REV=df09fa9 OUT=build/mixed-offsets SEEDS=2718 PASSES=6 BATCHES=300 \
  SWEEP_OFFSETS=1 taskset -c 3 sh "$driver"
nm -C build/mixed-offsets/pad0-0-ab | grep -E '(before|after)::(fp32|fp64|i64)'

# Tuned native targets
python3 tests/midpoints.py > build/midpoints.txt
clang -std=c11 -O3 -march=native -Iinclude -DCHECK_EXPONENT_MASK tests/masks.c -o build/masks
build/masks
```

Use `-mcpu=native` for the Apple mask test. On hosts without the baseline commit, set `BASE_INCLUDE` to an extracted include directory. The main CSV calls the candidate `selected` and the current driver calls it `finalist`. The `base` rows compare two copies of the reference. The `ab` suffix puts the reference first in link order. The `ba` suffix reverses it.
