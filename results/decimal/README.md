# Decimal tails and mixed parsing

The fixed 17-digit case now beats fast_float 9.0.1 on the Core i9-9880H in both precisions. The biggest improvement over the [previous scanner](../mixed/README.md) came from finishing decimals that cross the first 16 bytes. Mixed double on Intel improved much less and is sensitive to the order of measurement.

## Mixed inputs

Each reader parses the same 500,000 strings in a single call. The [stream measurements](stream.csv) use the ordinary C++20 `from_chars` overload without hints. The caller adds the result bits, error and consumed length to a checksum. Each time below is the median of four run medians in ns per conversion. The percentages average the four order-balanced changes defined below. A negative change means less time. Independent medians need not give the same percentage.

| Target | Type | Previous → current (ns) | Change | Change since [df09fa9](cumulative.csv) |
|---|---|---:|---:|---:|
| M3 Max | float | 12.173 → 11.748 | −3.42% | −31.77% |
| M3 Max | double | 12.360 → 11.770 | −5.22% | −27.76% |
| Core i9-9880H | float | 16.704 → 16.131 | −3.46% | −41.51% |
| Core i9-9880H | double | 19.409 → 19.262 | −1.17% | −28.08% |

The last column comes from a separate head-to-head run against the last commit. The first comparison uses the uncommitted headers from the previous study. [Rebuild them](#reproduce) before comparing. The [generator](../../bench/fuzz_corpus.h) samples lengths up to nine digits for float and seventeen for double, varies sign and point position, and includes exponents, early stops and out-of-range values.

## Batches of 1,000 conversions

[All profiles and p95 times](measurements.csv) include both link orders, per-seed results, two copies of the baseline as a control, a second Intel run, 64-byte function alignment and a second caller. The table uses the `verify` runs and the same order-balanced statistic as above.

| Input | M3 float | M3 double | Intel float | Intel double |
|---|---:|---:|---:|---:|
| Mixed | −2.83% | −4.87% | −3.75% | −1.45% |
| Short | −1.37% | −2.60% | −0.48% | −2.37% |
| Decimal | −0.55% | −2.92% | +0.03% | −2.21% |
| Exponent | −5.83% | −3.27% | −3.22% | −1.69% |
| 17 digits | −22.77% | −23.12% | −16.07% | −17.04% |
| 16–19 digits | −29.96% | −28.86% | −21.76% | −23.09% |
| IEEE round trip | −8.62% | −4.85% | −7.30% | −2.19% |
| 96–159 bytes | −2.35% | +0.38% | −0.54% | −0.87% |
| 512–575 bytes | −2.05% | −0.96% | −1.90% | −0.12% |
| 4096–4159 bytes | −0.54% | +0.02% | −0.65% | −0.02% |

The [driver](../../bench/experiments/layout/pairs.cpp) inserts the point after digit one in the 17-digit case. The new `wide` profile uses 16–19 digits with a nonzero first digit, a random interior point and an independent random sign. Some strings place the point outside the first window or reach 21 bytes. Round trips use the local standard library's shortest spelling of random finite IEEE values. Long bodies rotate through 16 batches of 256, 128 or 32 strings and include early stops and exponents. Changes close to zero on long inputs are inconclusive.

### Comparison with fast_float

These are [separate runs](fast_float.csv) with seed 740 and both link orders. Times are in ns per conversion. Both readers use the same compiler, options, input spans and checksum.

| Profile | M3 float | M3 double | Intel float | Intel double |
|---|---:|---:|---:|---:|
| Mixed | 22.271 → 11.812 | 25.251 → 11.562 | 32.813 → 15.450 | 36.929 → 18.141 |
| 17 digits | 7.479 → 5.708 | 8.083 → 5.667 | 15.474 → 13.371 | 14.797 → 13.254 |
| 16–19 digits | 22.480 → 9.562 | 22.230 → 9.604 | 34.776 → 16.996 | 34.401 → 17.233 |

### Execution order and placement

The second reader often benefits from reusing a batch. On Intel mixed double the average median change was −8.09% with the baseline first and +5.71% with the candidate first. The original median across all ratios gave +2.94%. The [summary script](../../bench/experiments/layout/summary.py) retains that figure in `delta_pct` and reports each order separately.

The new `balanced_pct` matches each batch across passes 0 and 1, 2 and 3, and so on. The reader order reverses in each pair. For each pair, compute the geometric mean of the two candidate/baseline time ratios. Take the median of those means in each run and convert to a percentage. This cancels a constant multiplicative second-reader advantage. It does not correct for frequency changes, interference or code placement. All samples, including slow Intel passes, remain in the data.

* Mixed Intel double gave −1.45% with this pairing, −0.84% on repeat, −2.96% aligned and −1.07% when reading strings and storing the result, position and error. The stream result was −1.17%. Treat this small difference cautiously.
* Across [32 Intel placements](placement.csv), float improved in 31 and double in 32 using the balanced metric. The original raw ratio improved in 30 and 29. One float layout cost 9.89%. The unchanged signed integer loop ranged from −12.15% to +13.65%.
* Two copies of the previous Mac float reader differed by up to 7.20% in the stream control. Reversing link order reversed the effect. With 64-byte alignment the control stayed within 0.72% and the changes were −3.43% for float and −4.82% for double.

## Implementation and checks

* The [SIMD scanner](../../include/fff/detail/parse/vector.h) maps the leading minus to zero after classifying the original bytes. Apple Clang emits `smax`, `tbl` and `udot`. Intel Clang emits `vpsubusb` before shuffling and isolates the first stop with `blsi` for the exponent check. One shuffle table now serves both signs on these targets, saving 4,624 bytes per table instance.
* If the first 16 bytes include a point and no other stop, the [decimal path](../../include/fff/detail/parse/decimal.h) can finish up to four more digits from a bounded overlapping load. It pads the overlap with ASCII zeros. The mantissa fits in 19 digits and the scale is between −18 and 0. Every nonzero result is normal, so the [converter](../../include/fff/detail/parse/binary.h) can omit range handling. Invalid tails return to the existing scanner. Extending the shortcut to five bytes made Intel mixed inputs slower.
* On Intel the high product shifts left by at most one bit so the guard position is constant. The uncertainty interval doubles conservatively. Possible ties still use the low product and exact comparison. On Apple a stop within the window finishes the mantissa immediately. For a complete signed exponent of one to three digits the [exponent reader](../../include/fff/detail/parse/scan.h) extracts sign and digits from the final word. Even `1e+7` has four readable bytes. The same strategy lost to the existing exponent path on Intel.
* This specialization increases code size. Mac text for the four readers and their helpers grew from 11,960 to 14,392 bytes. The corresponding Intel ELF symbols grew from 11,403 to 12,310 bytes. The Intel integer loops matched after relocation. No new target or runtime dispatch was added.

Both machines passed prefix masks, 480,936 guarded cases, the sanitized guard test, one million randomized inputs plus edge cases and the independent checks. The new guard cases substitute every byte value in short exponent fields and in the tail after byte 16. On the Mac, MPFR 4.2.2 checked both precisions on 1,251,448 strings and 50,000 scaled integers. A second Mac build exercised the Intel rounding arithmetic with the same MPFR inputs. Native Intel used the independent and differential suites. Wasmtime SIMD and SWAR each passed one million randomized cases plus edge cases.

## Reproduce

Apple Clang 21.0.0 used `-mcpu=native` on the M3 Max. Clang 21.1.8 used `-march=native` on the i9-9880H under Linux, pinned to CPU 3. Each reader builds separately with C++20 and `-O3 -DNDEBUG` without LTO. Run from the repository root. Use a separate output directory per machine and prepend `taskset -c 3` to the shell commands on Intel.

```sh
driver=bench/experiments/layout/run.sh
mkdir -p build/previous
git archive df09fa9 include/fff | tar -xf - -C build/previous
git apply --unidiff-zero --directory=build/previous/include results/decimal/baseline.patch
export BASE_INCLUDE=build/previous/include BATCHES=500 SEEDS="740 1729" PASSES=6
OUT=build/check-default sh "$driver"
PASSES=8 OUT=build/check-repeat sh "$driver"
BASE_REV=fast_float SEEDS=740 OUT=build/check-reference sh "$driver"
CXXFLAGS=-falign-functions=64 SEEDS=313 BATCHES=180 OUT=build/check-aligned sh "$driver"
CXXFLAGS=-DBENCH_STREAM PASSES=24 OUT=build/check-stream sh "$driver"
CXXFLAGS="-DBENCH_STREAM -falign-functions=64" PASSES=24 OUT=build/check-stream-aligned sh "$driver"
BASE_INCLUDE= BASE_REV=df09fa9 CXXFLAGS=-DBENCH_STREAM PASSES=24 OUT=build/check-cumulative sh "$driver"
# Intel Linux ELF only
SWEEP_OFFSETS=1 SEEDS=313 BATCHES=200 PASSES=8 OUT=build/check-offsets taskset -c 3 sh "$driver"
```

The [baseline patch](baseline.patch) reconstructs the exact pre-experiment headers from df09fa9. The driver labels two baseline copies `base` and the new implementation `finalist`. The separate string controls in `measurements.csv` use `best` on Mac and `selected` on Intel. They use seed 313, 180 batches and six passes. Warmup is excluded throughout.
