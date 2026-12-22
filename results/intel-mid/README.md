# Decimal int64 over 4–15 digits

Clang 21.1.8 on an Intel Core i9-9880H used C++20, -O3 and -march=native on CPU 2. The [public benchmark](https://github.com/gen740/fff/blob/12cf7dd93242a5d92b3fd71ef169716ed4411d3a/results/hints/x86_64/integers/summary.csv) for ordinary int64 took **5.822 ns** per input in the middle run by median time. Its p95 was 6.183 ns. The advanced API exceeded 6 ns. The [previous implementation](../intel-int64/README.md) was slightly faster on mixed input.

## Ordinary and advanced APIs

The [batch archive](public.csv.gz) retains int64 timings from three interleaved runs of each build. All use seed 740, one million inputs in batches of 1,000, a warmup pass and nine rounds. Columns below give the three medians in ns. The original schedule shuffled two calls for integer input. The new schedule randomly chooses which parser goes first and separates repeated visits for floating-point hints.

| Kernel | Driver | Ordinary | Advanced |
|---|---|---|---|
| 32-byte | previous | 5.747, 5.8075, 5.799 | 5.763, 5.803, 5.8075 |
| split | previous | 5.809, 5.815, 5.823 | 6.082, 6.072, 6.081 |
| split | current | 5.817, 5.825, 5.822 | 6.083, 6.085, 6.082 |

## Matched kernel comparison

The [driver](../../bench/int_kernels.cpp) samples complete tokens from a mixed buffer. It selects up to 12,000 per length, excluding the sign from the digit count. The addresses are scattered. Mixed input instead visits all one million strings, including partial and out-of-range cases. These access patterns differ. Each table entry is the median of the four placement medians in ns. See [summary.csv](summary.csv) for individual placements, p95 and paired ratios.

| Digits or group | Old 16-byte | Previous 32-byte | Split | Wins over old by placement |
|---|---:|---:|---:|---:|
| all | 7.367 | 5.869 | 5.912 | 4/4 |
| 4 | 5.396 | 6.889 | 5.296 | 4/4 |
| 5 | 5.435 | 6.947 | 5.342 | 4/4 |
| 6 | 5.418 | 6.925 | 5.316 | 4/4 |
| 7 | 5.421 | 6.933 | 5.322 | 4/4 |
| 8 | 5.446 | 6.944 | 5.341 | 4/4 |
| 9 | 5.437 | 6.948 | 5.357 | 4/4 |
| 10 | 5.435 | 6.914 | 5.316 | 4/4 |
| 11 | 5.427 | 6.957 | 5.326 | 4/4 |
| 12 | 5.426 | 6.931 | 5.320 | 4/4 |
| 13 | 5.446 | 6.989 | 5.359 | 4/4 |
| 14 | 5.427 | 6.954 | 5.333 | 4/4 |
| 15 | 5.415 | 6.926 | 5.307 | 4/4 |
| 17 | 9.814 | 7.020 | 6.578 | 4/4 |
| 19 | 9.710 | 6.937 | 6.519 | 4/4 |
| partial | 6.611 | 6.287 | 5.782 | 4/4 |
| range | 12.950 | 3.457 | 3.022 | 4/4 |

At offsets 0, 16, 32 and 48 within a cache line, mixed medians were 5.821, 5.983, 5.840 and 6.126 ns. Seven digits took 5.342, 5.338, 5.306 and 5.294 ns. The differences from the old scanner are small. Code layout matters.

## Implementation

The [split scanner](../../include/fff/detail/parse/integer64.h) (kernel 9 in the archive) handles 2–16 bytes in one XMM register. One control row enables complete four-byte loads, then selects the nonoverlapping digits from the two pairs inserted by vpinsrw. A seven-byte span supplies bytes 0–3, 4–5 and 5–6. The shuffle removes the duplicate byte 5. At 17–31 bytes both 16-byte endpoint loads are safe. A shuffle removes the overlap before joining the lanes. All other lengths retain checked handling. These paths accept an optional sign and stop at the first non-digit. The [generator](../../tools/shuffle.py) checks the splice indices.

The unsigned path and the GCC default are unchanged. The [experiment headers](../../bench/experiments/README.md) retain kernels 4 and 8 for comparison. The improvement over the previous 32-byte kernel comes from the narrower reduction and the long-span loads. Intrinsics and hand-written inserts were close. Only the measured Intel tuning family selects the split implementation automatically.

Both compilers passed C11, guarded integer inputs and independent conversions. The guard run also passed with GCC ASan and UBSan on kernel 9. The API comparison found no differences across 16,281,600 inputs.

```sh
MATRIX=integers OUT=build/public CXX=clang++ taskset -c 2 sh bench/hint_matrix.sh native
INT64_STUDY=1 ALIGN=1 CXX=clang++ OUT=build/study/clang taskset -c 2 sh bench/int_kernels.sh
INT64_STUDY=1 ALIGN=1 CXX=g++ OUT=build/study/gcc taskset -c 2 sh bench/int_kernels.sh
python3 bench/int_kernel_report.py build/study --int64 > build/study/summary.csv
```
