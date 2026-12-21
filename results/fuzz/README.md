# Fuzz timing distributions

These results use the original fixed comma suffix. Current timing runs use [type-specific inputs](../../bench/fuzz_corpus.h) with a 10% ceiling on range errors. Set `CXXFLAGS=-DFFF_FUZZ_LEGACY` to reproduce the archived input sequence.

[Float and double](floating.svg) · [Integers](integer.svg) · [Double formats](formats.svg) · [Summary](summary.csv) · [Input outcomes](cases.csv)

Apple M3 Max, Apple Clang 21, C++20, -O3 -mcpu=native, nearest rounding. The two libraries use their normal header defaults. Run `CXXFLAGS=-DFFF_FUZZ_LEGACY sh bench/fuzz_times.sh` from the root to rebuild and time the suite. Run `python3 bench/fuzz_histogram.py` to regenerate the SVGs from [raw times](times.csv.gz). The shell script also renders PNGs when rsvg-convert is available.

The shared [generator](../../tests/fuzz_inputs.h) produces 1,000,000 randomized inputs with seed 740. Fixed edge cases and the pre-mutation libc check are excluded from timing. Each input is a separate bounded span. Both parsers receive the same spans, including empty strings, invalid bytes, overflows and trailing delimiters. Result bits, status and offset agreed before timing in all eight modes. The driver checks a batch checksum after timing. Generation, comparisons and file output are outside the timer.

Each point is the median of nine mean times for the same 125 inputs. One warmup round is discarded. Batch order and parser order are randomized. Raw times are whole-batch nanoseconds. Heights show percentages of 8,000 batches. Floating histograms round to the nearest ns, integer histograms to the nearest third of a ns. The last bin includes all larger rounded values. Speedups are medians of paired batch ratios. These distributions measure batched throughput, not individual call latency. Results depend on input mix, especially rejection rates.

In a separate untimed replay, the [midpoint trace](midpoints.csv) records zero-based batch index, decimal scale q and binary midpoint exponent k at each entry to fff_above for general double. All 91 batches in the final rounded bin contained an exact comparison with k below -600. The maximum observed batch median was 99.328 ns per input. This is a correlation, not an isolated cost measurement.
