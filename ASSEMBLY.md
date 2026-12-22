# Apple Silicon assembly tuning

Apple M3 Max, Apple Clang 21, C11, -O3 -mcpu=native. The comparison links separate C objects with a C++20 driver. The driver shuffles their order within each batch, checks a result checksum against the reference, discards a warmup and records 15 rounds. Most cases have 16 batches per round. Single passes the exact end of the token. Stream passes the end of the corpus.

## What improved

Median ns per streamed double. The last two columns are median paired speedups, so the ratio of the displayed times can differ. Previous uses the old two-mask schedule and 64-byte loop. Matched uses the new algorithm entirely with intrinsics. Selected is the current Apple default.

| Case | Previous | Matched | Selected | vs previous | vs matched |
|---|---:|---:|---:|---:|---:|
| Short | 7.42 | 6.92 | 6.81 | 1.088 | 1.016 |
| Exponent | 15.77 | 15.46 | 15.32 | 1.029 | 1.010 |
| 17 digits | 13.26 | 12.85 | 12.64 | 1.048 | 1.014 |
| Mixed | 13.51 | 12.89 | 12.88 | 1.051 | 1.002 |
| Long | 58.59 | 48.83 | 48.83 | 1.180 | 1.011 |
| Shortest | 16.59 | 16.37 | 16.14 | 1.026 | 1.011 |

Across the six cases, the geometric mean of the double speedups against the previous implementation is 1.069 for streams and 1.051 for single tokens. Against matched intrinsics it is 1.011 and 0.998 respectively. Single 17-digit tokens lose 1.6% against matched intrinsics. Mixed and long stream interquartile ranges against matched intrinsics include parity. Long uses 64 tokens per batch and has particularly high variance. The selected configuration favors streams and has a small overall advantage when single and stream receive equal weight.

For float the forced mask ASM measured 1.000 for streams and 0.998 for single against matched intrinsics. We kept the intrinsic first-point mask for float. For the subsequent integer work see the [decimal integer study](results/integers/README.md). Full per-batch statistics are in [double.csv](results/assembly/double.csv) and [float.csv](results/assembly/float.csv). The corresponding compressed raw files are in [results/assembly](results/assembly).

## Instructions and tradeoffs

* In the [selected first-point mask](include/fff/detail/parse/arm64.h) (schedule 10 in the archived data), B marks non-digits after excluding the sign and D marks points. The first stop is the low bit of B. The token end is the low bit of B & ~(D & -D). An earlier separator still wins, a second point still terminates, and D=0 needs no special case. The least bit of the first four-bit SHRN point marker already lines up with B. Removing the redundant point mask allows NEG and AND to run alongside digit classification. The selected object issues CMEQ before SUB and overlaps both SHRN operations with the other chain. Clang's intrinsic object emits the point comparison later. Timing also includes register allocation and code placement.
* The second shuffle table plane removes sign-dependent index correction and a vector add. It costs 4,624 extra bytes. Compare oneplane with selected. The [long tail](include/fff/detail/parse/scan.h) keeps four vectors and locates the first failing byte with a weighted pairwise sum. A final bounded 64-byte load can overlap a previously verified block. This avoids rescanning the final fragment byte by byte. The [long experiments](results/assembly/long.csv) favored retaining the intrinsic maximum reduction.
* [The complete ARM64 kernel](bench/experiments/fff/chain.h) loads and processes a full 16-byte window, tests FPCR and handles short binary64 conversion. On an exponent or continuation it returns the mantissa, point and stop to the common code. Shorter buffers use the bounded prefix routines. The earlier whole kernel reprocessed the prefix on a miss. Mixed stream time fell from 17.52 to 13.37 ns with the new complete candidate, including its updated mask and tail. The selected partial kernel measured 12.88 ns. The three [complete variants](results/assembly/tails.csv) remain experimental.
* The [grid](results/assembly/grid.csv) covers mask encodings, sign planes and ASM reduction. The [order search](results/assembly/orders.csv) generated 64 valid instruction orders from two independent chains. The leading order was within 0.1% of the hand schedule on the geometric mean of short, integer spelling, exponent, 17 digits, mixed and shortest across both modes. We kept the simpler hand schedule. [Four-digit tail experiments](results/assembly/weights.csv) compare a base-65536 weighted multiply with the ordinary pair reduction. There was no consistent gain across cases.
* On x86-64, FFF_STOPS=10 uses BLSI on the point mask, then ANDN and TZCNT. FFF_WEIGHTED=5 tests PDEP to expand four bytes into 16-bit lanes. Both live in the [experiment headers](bench/experiments/README.md) and were only cross-compiled and disassembled. The new schedules have no Intel or AMD timing claims.

## Separate reference comparison

The [C++ double run](results/assembly/cpp-double.csv.gz) against fast_float 9.0.1 measured stream speedups of 2.61× short, 1.74× exponent, 1.51× 17 digits, 1.76× mixed, 12.92× long and 1.17× shortest. The [symmetric noinline run](results/assembly/cpp-boundary.csv.gz) gave 2.47× short and 12.58× long. [Float](results/assembly/cpp-float.csv.gz) still lost on Natural Earth and shortest at 0.90× and 0.96×. These are separate comparisons with different code generation and cache behavior. Use the matched C runs to estimate the effect of handwritten instructions.

## Reproduction

Run on Apple Silicon with dot product. The driver builds `selected` from the public headers and the candidates from a separate [experiment tree](bench/experiments/README.md). Omit the last file argument to skip Natural Earth. The [README](README.md) describes its extraction. The order, grid and tail data were collected during development and the final comparisons were repeated after selecting the defaults.

```sh
export CC=clang CXX=clang++ ARCH=-mcpu=native
PHASE=grid ROUNDS=3 python3 bench/schedule.py build/grid build/geo.txt
PHASE=orders ROUNDS=4 python3 bench/schedule.py build/orders build/geo.txt
PHASE=tails ROUNDS=10 python3 bench/schedule.py build/tails build/geo.txt
PHASE=long ROUNDS=12 python3 bench/schedule.py build/long build/geo.txt
PHASE=weights ROUNDS=8 python3 bench/schedule.py build/weights build/geo.txt
PHASE=final ROUNDS=15 python3 bench/schedule.py build/final64 build/geo.txt
PHASE=final ROUNDS=15 PRECISION=float python3 bench/schedule.py build/final32 build/geo.txt
SUITES="double float boundary" sh bench/suite.sh cpp-current build/geo.txt
otool -tv build/final64/selected.o
otool -tv build/final64/matched.o
sh bench/check-arm.sh
sh bench/check-core.sh
sh bench/sanitize.sh
```

The mask test enumerates all 65,536 non-digit patterns with multiple point placements and both signs. It also varies the length, point position and every possible byte at a second position. Protected-page tests cover both ends of the page, partial 64-byte tails and four rounding modes. MPFR independently checked 220,700 decimal strings at both precisions.
