# Mixed decimal int64 on Intel AVX2

On an Intel Core i9-9880H the Clang build of `fff::from_chars` took **5.803 ns per int64 conversion**, down from 6.112 ns. All six run medians were below 6 ns. The median time for uint64 fell from 7.417 to 5.936 ns. The 95th percentile of int64 batch times is still above 6 ns.

## Public API

The [driver](../../bench/hint_matrix.cpp) used Linux logical CPU 2, Clang 21.1.8, C++20, `-O3 -march=native` and fast_float 9.0.1. CPU frequency varied freely. The seed-740 [corpus](../hints/x86_64/integers/cases.csv) contains 1,000,000 int64 strings, including 500,161 negatives, 157,226 partial conversions and 49,785 range errors. The generator samples lengths from 1 to 19 digits for in-range numbers. Range inputs have 20 digits. The [input generator](../../bench/fuzz_corpus.h) was unchanged.

The driver checks values, errors and stop pointers for every input, then shuffles batches and parser order. Each timing averages 1,000 conversions. After one warmup round it records nine rounds for 9,000 pairs. The first three runs used each build separately. We repeated the comparison in old/new, new/old and old/new order. Each entry below is the median of the six run-level statistics in ns per conversion. Speedup uses the median paired fast_float time divided by fff time within each run.

| Type and API | Previous p50 | New p50 | New p95 | fast_float p50 | Speedup |
|---|---:|---:|---:|---:|---:|
| int64 ordinary | 6.112 | 5.803 | 6.187 | 17.801 | 3.068× |
| int64 advanced | 6.243 | 5.803 | 6.178 | 17.771 | 3.063× |
| uint64 ordinary | 7.417 | 5.936 | 6.359 | 15.148 | 2.552× |
| uint64 advanced | 7.400 | 5.933 | 6.312 | 15.765 | 2.659× |
| int32 ordinary | 6.534 | 6.525 | 6.773 | 14.607 | 2.240× |
| uint32 ordinary | 6.410 | 6.405 | 6.699 | 13.118 | 2.048× |

The new int64 medians were 5.8065, 5.8025, 5.760, 5.831, 5.801 and 5.804 ns. The [archived summary](public/summary.csv) shows run 2, the middle int64 median of the initial three runs. In that run, 7,032 of 9,000 batches averaged under 6 ns. The [raw timings](public/times.csv.gz) include all eight integer conditions.

In [runs.csv](runs.csv) and [batches.csv.gz](batches.csv.gz), `active` and `repeat-old` identify the previous default remeasured on this host. `selected` and `repeat-new` identify the new build. Batch times are in ns per 1,000 conversions. The earlier int64 runs are also retained. `baseline` is the [16-byte implementation](../intel-integers/README.md), `explicit` is the [explicit stop-bit experiment](explicit-end/summary.csv), and `previous` is the original 32-byte build with a four-byte suffix load.

## What changed

* The [scanner](../../include/fff/detail/parse/integer64.h) handles 2–31 bytes in one path. It uses a masked load for complete four-byte words, then reads two bytes at the end and two at the last multiple of four that has at least two bytes available. Both reads are in bounds even for a two-byte input. For example, with seven bytes the two pairs cover positions 5–6 and 4–5. A [single control vector](../../tools/shuffle.py) selects positions 4, 5, 6 and then zeros. The first zero guarantees a stop bit.
* For signed inputs Clang uses two hand-written `vpinsrw` instructions to place the pairs directly into an XMM register. The optional sign stays in the input window. Saturating subtraction turns it into zero. The first non-digit determines the prefix length.
* The input length permits an early check for potential overflow, independent of the SIMD stop count. A complete overlong number starting in a nonzero digit can immediately return a range error. A short prefix followed by a delimiter still goes through the vector reduction. The reduction combines groups of up to 8, 8 and 4 digits. A 20-digit uint64 is checked using the first 16 and final 4 digits separately to detect wraparound.
* The checked helper handles long spans and overlong runs with leading zeros. It returns a pointer and a magnitude in two registers. For signed overflow it can use UINT64_MAX as a sentinel. For unsigned input it stops at the overflowing digit so UINT64_MAX remains a valid result. Error handling still consumes the full digit run.

## Alignment and assembly

The [matched driver](../../bench/int_kernels.cpp) randomizes kernel order within each batch and checks the results. Each entry below is the median of four p50 times in ns at offsets 0, 16, 32 and 48 modulo 64. The [summary](summary.csv) includes the per-layout results, p95 and paired ratios. The final column uses the compiler-specific default.

| Compiler and type | 16-byte intrinsics | 32-byte intrinsics | ASM loads | ASM loads and reduction | Default |
|---|---:|---:|---:|---:|---:|
| Clang 21.1.8 int64 | 7.252 | 5.826 | 5.810 | 5.920 | 5.813 |
| Clang 21.1.8 uint64 | 7.712 | 5.941 | 6.014 | 6.146 | 5.940 |
| GCC 15.2.0 int64 | 7.969 | 9.110 | 9.123 | 9.719 | 7.954 |
| GCC 15.2.0 uint64 | 7.797 | 5.649 | 5.662 | 5.732 | 5.644 |

Clang's signed default measured 5.745, 5.9315, 5.685 and 5.880 ns. The paired advantage of the ASM loads over intrinsics was about 0.2% across offsets, with one reversal. The improvement comes mainly from the algorithm. Clang uses intrinsics for unsigned input. GCC retains the 16-byte signed path and uses the wider intrinsic kernel for unsigned input. These selections apply to the measured Intel tuning family. AMD has not been measured.

Fixed-length groups select complete tokens by digit count and skip intervening strings in memory. Access patterns differ from those in the mixed corpus. For Clang int64 the 16-byte kernel still beats the new default on seven-digit inputs, 5.395 vs 6.888 ns. The new default improves 19-digit inputs from 9.720 to 6.907 ns, partial conversions from 6.516 to 6.193 ns and range errors from 12.791 to 3.432 ns.

## Checks and reproduction

A separate build read the seed at runtime. The int64 medians were 5.804 ns for seed 740, 5.813 for 1, 5.8145 for 42, 5.811 for 741 and 5.812 for 2026. All distributions used one million strings. The [check summaries](checks.csv) and [batch times](checks-batches.csv.gz) also include three runs forcing the [archived intrinsic kernel](../../bench/experiments/README.md) with `-DFFF_INT_KERNEL=6`. The latter used the original driver.

Both compilers passed C11 checks, 863,016 guarded spans per integer build, and independent checks of 300,000 decimal pairs and 1,200,000 integer cases. GCC also ran the guard tests with AddressSanitizer and UndefinedBehaviorSanitizer on kernel 8. The reference compatibility run reported zero differences in 16,281,600 cases. The library itself does not depend on the reference.

Run from the repository root on an AVX2 Linux x86-64 host. Use separate output directories for repeated runs. Only the matched comparison controls function placement.

```sh
MATRIX=integers OUT=build/int64-public CXX=clang++ ARCH=-march=native taskset -c 2 sh bench/hint_matrix.sh native
INT64_STUDY=1 ALIGN=1 CXX=clang++ OUT=build/int64/clang taskset -c 2 sh bench/int_kernels.sh
INT64_STUDY=1 ALIGN=1 CXX=g++ OUT=build/int64/gcc taskset -c 2 sh bench/int_kernels.sh
python3 bench/int_kernel_report.py build/int64 --int64 > build/int64/summary.csv
clang++ -O3 -march=native -std=c++20 -Iinclude tests/integers.cpp -o build/int64/guard
build/int64/guard
```

For the seed check, build a temporary copy of the driver. The seed affects corpus generation only.

```sh
sed 's/fuzz_default_seed, small/std::strtoull(std::getenv("FFF_SEED"), nullptr, 10), small/' bench/hint_matrix.cpp > build/int64/seeds.cpp
clang++ -O3 -march=native -std=c++20 -Iinclude -Ibench build/int64/seeds.cpp -o build/int64/seeds
for k in 740 1 42 741 2026; do
  FFF_SEED="$k" taskset -c 2 build/int64/seeds --integers > "build/int64/$k.csv" 2> "build/int64/$k-counts.csv"
done
```
