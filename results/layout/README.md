# Function placement and long digit runs

The chosen change speeds up `from_chars` when digits remain after the mantissa fills. It keeps the existing inline writers, public API, rounding and bounded loads. The speedups below apply to long inputs. On ordinary mixed inputs the changes are comparable to the variation between two copies of the same code.

## Paired measurements

The table reports time per conversion in ns, including the caller’s checksum. Each time is the median of four run medians. The change is the mean of the four median paired changes, computed as `100 × (candidate time / baseline time − 1)` on the same batch. A negative value means less time. The [CSV](measurements.csv) includes the medians, p95 and paired changes for each seed, link order and control.

| Decimal body | Type | M3 Max before → after | Change | i9-9880H before → after | Change |
|---|---|---:|---:|---:|---:|
| Mixed | float | 17.65 → 17.60 | −0.1% | 24.24 → 24.09 | −0.6% |
| Mixed | double | 16.48 → 16.44 | −0.2% | 23.94 → 23.81 | −1.4% |
| 96–159 bytes | float | 14.89 → 14.40 | −2.8% | 40.15 → 27.87 | −30.2% |
| 96–159 bytes | double | 16.60 → 16.44 | −1.2% | 40.13 → 30.69 | −23.2% |
| 512–575 bytes | float | 21.00 → 17.25 | −17.0% | 59.14 → 34.38 | −42.1% |
| 512–575 bytes | double | 22.46 → 19.69 | −13.1% | 56.27 → 37.20 | −33.7% |
| 4096–4159 bytes | float | 61.19 → 57.28 | −7.1% | 225.95 → 68.72 | −69.6% |
| 4096–4159 bytes | double | 62.50 → 58.59 | −7.3% | 182.84 → 73.11 | −61.8% |

The long bodies start with `1.` and random digits. One third end there, one third replace a digit at a random position from byte offset 21 onward with `@`, and one third append `e-3`. These are warm, repeated batches with some early exits. Their timings cannot be used as throughput for complete strings of the stated length. For 96, 512 and 4096 the driver rotates through 16 batches of 256, 128 and 32 strings respectively.

Mixed and short profiles use [the performance corpus](../../bench/fuzz_corpus.h), with 1,000 distinct batches of 1,000 inputs per seed. Short selects the input generator. Every call uses the ordinary API. Profile 17 inserts a decimal point after the first of 17 random digits. Integer profiles 7 and 16 have 7 and 16–19 digits respectively.

## What mattered

* **Apple Silicon.** The [128-byte loop](../../include/fff/detail/parse/arm64.h) issues four paired loads and reduces eight vectors. The successful pointer increment has no data dependency on the horizontal maximum. In one NEON version Clang used `csel` to choose an increment of zero or 128 using the result of that reduction. Each new load then waited for the last block. The selected assembly branches on failure and leaves that block for the existing 64-byte scanner. Unrolling to 128 bytes helped more than increasing alignment. We tested the loop without padding and with `.p2align` 4 through 7. The selected 64-byte boundary performed well in both caller shapes. It did not consistently beat 32 bytes.
* **Intel AVX2.** The [Clang kernel](../../include/fff/detail/parse/vector.h) maps digits to the lowest ten signed byte values and reduces 256 bytes with signed maxima. One mask tests the block. A failure bounds the subsequent search to that block. A pair of 32-byte vectors locates the first non-digit. Any overlap in the final load is already validated. The intrinsic version performed better on the 512-byte profile than the 256-byte assembly loop with `.p2align 6`. Both were competitive around 4 KiB.
* **Layout sensitivity.** With default alignment the Intel signed 64-bit mixed case appeared to improve by 7.7%. Two unmodified copies varied from −15.8% to +9.5%. With `-falign-functions=64` the observed change was +0.5%. The long-input gains survived that control. The Intel short float and 17-digit double cases rose by 1.1% and 0.7% in the main run. Neither establishes a stable regression across callers.
* **Code size.** In the four-reader benchmark, Mach-O text grew from 11,612 to 12,472 bytes. On Intel the sum of the four reader symbols and their emitted parser helpers grew from 9,507 to 10,836 bytes. These sizes depend on the caller and compiler.

## Function attributes

The writer experiment measured both ordinary and overwrite output for successful parses of mixed and short inputs, plus finite random IEEE values. The table shows representative changes for ordinary mixed output on holdout seed 1729, averaged over both link orders. The starting point already forced inlining on the main writer. The separate kernel kept the precision and overwrite mode as compile-time parameters.

| Trial | M3 float | M3 double | Intel float | Intel double |
|---|---:|---:|---:|---:|
| Remove forced inlining | +84.5% | +61.6% | +53.2% | +29.4% |
| Force remaining inline helpers | +0.3% | +0.6% | −0.8% | +2.7% |
| Add cold to existing noinline helpers | +0.0% | +0.3% | −2.2% | +0.2% |
| Separate hot, noinline kernel aligned to 64 | +13.7% | +6.2% | +11.7% | +1.2% |

We retained the existing writer attributes. Moving just the integer overflow helper to cold code also failed to reproduce the improvement seen when changing all cold paths together.

## Reproduce the parser comparison

The [driver](../../bench/experiments/layout/run.sh) builds the same caller twice in separate namespaces, reverses object order and includes a baseline against itself. It checks result checksums before and during timing. Dedicated correctness tests check values and end pointers separately. The original measurement used the working tree at `0dc794d` with pending formatting-table changes. The script uses the committed headers as its parser baseline. Both versions emitted identical reader instructions on the Mac.

```sh
# Apple M3 Max, Apple Clang 21.0.0
OUT=build/layout-mac sh bench/experiments/layout/run.sh

# Intel Core i9-9880H, Clang 21.1.8
OUT=build/layout-intel taskset -c 3 sh bench/experiments/layout/run.sh

# Additional control on either machine
OUT=build/layout-aligned CXXFLAGS=-falign-functions=64 SEEDS=42 BATCHES=200 PASSES=6 \
  sh bench/experiments/layout/run.sh
```

The default flags are C++20, `-O3 -DNDEBUG` and `-mcpu=native` on ARM or `-march=native` on Intel. Use `BASE_INCLUDE` and `CANDIDATE_INCLUDE` for local header trees. Runs labeled `confirm` used seeds 740 and 1729, with one warmup and eight measured passes per seed and link order. Each pair of passes balances which copy runs first on every batch. `base` compares identical sources. `finalist` compares the selected headers with the baseline. `ab` puts the baseline object first and `ba` reverses them. The additional control is labeled `aligned`.
