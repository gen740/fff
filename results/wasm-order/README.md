# Same-batch repetition on Wasmtime

The old schedule shuffled eight calls per mixed batch. Four fff variants and four fast_float variants visited the same 1,000 strings consecutively. In a diagnostic build we recorded the shuffled position of each call and how many times its own library had already visited those strings. The table shows the unhinted float API grouped by that second number. Each row covers 9,000 calls.

| Build | Library | First visit | Second | Third | Fourth |
|---|---|---:|---:|---:|---:|
| [SWAR](swar.csv.gz) | fff | 22.709 | 21.958 | 17.500 | 16.208 |
| SWAR | fast_float | 26.459 | 26.250 | 26.250 | 26.250 |
| [SIMD](simd.csv.gz) | fff | 25.459 | 24.625 | 18.688 | 17.208 |
| SIMD | fast_float | 26.438 | 26.125 | 26.125 | 26.166 |

Values are medians in ns per conversion. The files include double as well. Positions and ranks start at zero. Raw times are ns per batch. The two peaks track repeat order, even though each condition uses the same corpus and conversion checks. The results are consistent with branch prediction or cache reuse. The experiment does not distinguish those mechanisms.

The [new driver](../../bench/hint_matrix.cpp) shuffles the 1,000 batches and rotates each hint by a quarter of the list for mixed inputs or a fifth for short inputs. Each visit times only one pair of parsers in random order. This keeps each comparison on the same bytes. Hint controls use the same batch and round at a separate visit. There is still a first and second parser within a pair. We keep every sample after one warmup round.

For the unhinted float API, the old 12–17 ns cluster disappeared. The updated median paired speedup fell from 1.288× to 1.204× on [SWAR](https://github.com/gen740/fff/blob/12cf7dd93242a5d92b3fd71ef169716ed4411d3a/results/hints/wasmtime-swar/summary.csv) and from 1.201× to 1.066× on [SIMD before changing the parser](simd-before.csv). The final archives retain ordinary variation across rounds.

## Selecting the first scan

The separated schedule exposed four losses for mixed float inputs with the advanced API. The previous SIMD build took 24.04–24.13 ns for these calls. We kept the [batch times](simd-before.csv.gz) and switched the first float scan to SWAR in SIMD-enabled builds. A length-dependent choice at 8, 16 or 32 bytes was slower than selecting by type. Double retains its vector scan. The [final SIMD-enabled run](https://github.com/gen740/fff/blob/12cf7dd93242a5d92b3fd71ef169716ed4411d3a/results/hints/wasmtime-simd/summary.csv) took 22.42–22.58 ns on the four cases and reached at least 1.05× relative to fast_float. The no-hint ordinary float ratio is 1.161×. Short float and mixed double times rose slightly in this run. Timings here are specific to Wasmtime on Apple M3 Max.
