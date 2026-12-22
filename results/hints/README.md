# Integer and floating-point parsing against fast_float 9.0.1

We measured [fff at c109cdc](https://github.com/gen740/fff/commit/c109cdcfc4a698e0863a50b2419ab27f5ff830d1) with the [updated decimal scanner](../decimal/README.md). Each of four targets runs both C++ range APIs on one million inputs per condition. The floating-point matrix covers float and double in general format with a period as the decimal point and eight combinations of hints. The integer matrix covers signed and unsigned 32-bit and 64-bit decimal integers. The advanced API receives explicit default options. This gives 32 floating-point and 8 integer conditions per target.

Open the [benchmark page](../../docs/benchmarks/index.html) locally to browse all 160 conditions. Choose the type, target, API, aggregation and hints above the plots. Links in the table of contents keep the current selection. Each cell links to the two time distributions, the paired speedup and, for hinted calls, each parser’s comparison with its own no-hint run. The pages use HTML, CSS and inline SVG. They work offline without JavaScript or a web server.

The [summary CSV](../../docs/benchmarks/histograms.csv) includes two ways to aggregate the same measurements. With all 9,000 pairs the median speedup exceeds 1× in 160 of 160 conditions. Taking each parser’s median over nine rounds per batch before division gives 160 of 160. Each observation averages 1,000 conversions.

The [repeat-order study](../wasm-order/README.md) explains why the current driver separates visits to each batch. This removes a large timing advantage on repeated Wasmtime inputs. All four targets use the new schedule.

## Reading the matrix

The tables use all 9,000 pairs. Each cell shows the median of fast_float time divided by fff time for the same batch and round. Values above 1× mean fff was faster. Time histograms start at 0 ns. The final bin includes all observations at or above the indicated threshold.

### Decimal integers

No floating-point hints apply. For signed types the sign is random. The generator samples digit counts uniformly for in-range numbers and includes partial conversions. Range errors account for 4.97–5.01% of each corpus.

| Type | ARM64 ordinary | ARM64 advanced | x86_64 ordinary | x86_64 advanced | Wasm SIMD ordinary | Wasm SIMD advanced | Wasm SWAR ordinary | Wasm SWAR advanced |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| int32 | 1.624× | 1.630× | 2.270× | 2.373× | 1.492× | 1.492× | 1.492× | 1.492× |
| uint32 | 1.371× | 1.402× | 2.164× | 2.040× | 1.367× | 1.369× | 1.366× | 1.368× |
| int64 | 2.188× | 2.181× | 3.025× | 2.844× | 1.442× | 1.442× | 1.445× | 1.446× |
| uint64 | 1.452× | 1.437× | 2.666× | 2.614× | 1.393× | 1.391× | 1.392× | 1.393× |

See the [medium-length tests](../intel-mid/README.md) for the current default, the [64-bit integer study](../intel-int64/README.md) for the prior Clang path and the [Intel comparison](../intel-integers/README.md) for the earlier timings and the per-length comparison of general, SWAR, AVX2 and assembly kernels.

### Floating point

S means unpredictable_sign, R means assume_round_to_nearest, and N means short_numbers.

#### from_chars

| Hints | Corpus | ARM64 float | ARM64 double | x86_64 float | x86_64 double | Wasm SIMD float | Wasm SIMD double | Wasm SWAR float | Wasm SWAR double |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| None | mixed | 1.901× | 2.213× | 2.373× | 2.241× | 1.163× | 1.265× | 1.202× | 1.274× |
| S | mixed | 1.801× | 2.068× | 2.110× | 2.001× | 1.117× | 1.238× | 1.166× | 1.227× |
| R | mixed | 1.900× | 2.208× | 2.440× | 2.358× | 1.130× | 1.239× | 1.174× | 1.243× |
| S + R | mixed | 1.802× | 2.045× | 2.268× | 2.025× | 1.113× | 1.239× | 1.161× | 1.223× |
| N | short | 1.754× | 1.694× | 1.656× | 1.495× | 2.029× | 1.993× | 2.075× | 2.049× |
| S + N | short | 1.706× | 1.678× | 1.353× | 1.307× | 2.078× | 2.062× | 2.102× | 2.099× |
| R + N | short | 1.761× | 1.724× | 1.589× | 1.734× | 2.020× | 2.000× | 2.051× | 2.057× |
| S + R + N | short | 1.759× | 1.701× | 1.408× | 1.274× | 2.061× | 2.028× | 2.075× | 2.055× |

#### from_chars_advanced

| Hints | Corpus | ARM64 float | ARM64 double | x86_64 float | x86_64 double | Wasm SIMD float | Wasm SIMD double | Wasm SWAR float | Wasm SWAR double |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| None | mixed | 1.965× | 2.246× | 2.296× | 2.190× | 1.076× | 1.210× | 1.109× | 1.221× |
| S | mixed | 1.836× | 2.087× | 2.203× | 1.893× | 1.059× | 1.191× | 1.118× | 1.180× |
| R | mixed | 1.976× | 2.272× | 2.427× | 2.179× | 1.058× | 1.179× | 1.094× | 1.176× |
| S + R | mixed | 1.874× | 2.103× | 2.139× | 1.989× | 1.053× | 1.187× | 1.108× | 1.175× |
| N | short | 1.759× | 1.759× | 1.572× | 1.626× | 2.007× | 1.993× | 2.040× | 2.028× |
| S + N | short | 1.789× | 1.768× | 1.337× | 1.290× | 2.054× | 2.030× | 2.068× | 2.064× |
| R + N | short | 1.830× | 1.804× | 1.730× | 1.772× | 1.986× | 1.993× | 2.020× | 2.043× |
| S + R + N | short | 1.853× | 1.775× | 1.285× | 1.292× | 2.014× | 2.007× | 2.035× | 2.043× |

## Isolating the effect of the hint

Each short batch also runs both ordinary APIs on the very same bytes. Compare the hinted column against its control in the summary. Comparing the mixed and short rows directly would confound code and input changes. The fff_gain and fast_float_gain columns are median paired ratios of each parser's control time to its hinted time. Each p50 or p95 is in ns per conversion. Raw rows store ns per 1,000-token batch.

## Measurements

| Target | Floating point | Decimal integers |
|---|---|---|
| ARM64 | [Summary](arm64/summary.csv) · [Counts](arm64/cases.csv) · [CSV.gz](arm64/times.csv.gz) | [Summary](arm64/integers/summary.csv) · [Counts](arm64/integers/cases.csv) · [CSV.gz](arm64/integers/times.csv.gz) |
| x86_64 | [Summary](x86_64/summary.csv) · [Counts](x86_64/cases.csv) · [CSV.gz](x86_64/times.csv.gz) | [Summary](x86_64/integers/summary.csv) · [Counts](x86_64/integers/cases.csv) · [CSV.gz](x86_64/integers/times.csv.gz) |
| Wasm SIMD | [Summary](wasmtime-simd/summary.csv) · [Counts](wasmtime-simd/cases.csv) · [CSV.gz](wasmtime-simd/times.csv.gz) | [Summary](wasmtime-simd/integers/summary.csv) · [Counts](wasmtime-simd/integers/cases.csv) · [CSV.gz](wasmtime-simd/integers/times.csv.gz) |
| Wasm SWAR | [Summary](wasmtime-swar/summary.csv) · [Counts](wasmtime-swar/cases.csv) · [CSV.gz](wasmtime-swar/times.csv.gz) | [Summary](wasmtime-swar/integers/summary.csv) · [Counts](wasmtime-swar/integers/cases.csv) · [CSV.gz](wasmtime-swar/integers/times.csv.gz) |

Native builds used C++20 and `-O3`. ARM64 used Apple Clang 21.0.0 and `-mcpu=native` on an Apple M3 Max. Linux x86_64 used Clang 21.1.8 and `-march=native` on an Intel Core i9-9880H pinned to logical CPU 2. CPU frequency was uncontrolled. The M3 Max also ran Wasmtime 50.0.0 with SIMD128 and scalar/SWAR builds from Emscripten 6.0.9 and `-O3`. Emscripten warned about Binaryen 133 where it expected 132. Both Wasm runs completed all input and checksum checks.

* Seed 740 produces a common mixed corpus per type for flags 0–3. Flags 4–7 share a short corpus. The short generator chooses a random sign and a length that leaves room for the sign. It varies the point position and includes small numbers with no point. Across 1,000,000 inputs, 949,827 were successful, complete decimal tokens of at most eight bytes, 25,115 stopped early and 25,058 were longer tokens.
* The driver checks the conversion result, length, and decimal syntax after generation. It rejects a short corpus with less than 90% compliance or any corpus above 10% range errors. For signed types, negative inputs and changes of sign must each account for 49–51% of the stream. Unsigned types have no signs. All timing uses round-to-nearest.
* Before timing, the driver compares exact value bits, stop positions and errors for each input against fast_float and the ordinary fff parser. It shuffles batch order and kernel order using seed 741, discards one warmup, records nine rounds and checks every timed batch checksum. Each cell has 9,000 paired observations.
* The [compatibility run](compat.csv.gz) exercises 15,900 configurations of from_chars_advanced with 1,024 cases each. The floating-point part covers 15 format variants, two decimal points, four combinations of space and leading-plus flags, eight hint masks, two types and five character types. The integer part covers bases 2–36, four flag combinations, nine types including bool, and five character types. The test deliberately includes inputs outside each hint's target distribution. The 90% rule applies to performance data.
* All 16,281,600 advanced conversions matched. Separate checks matched 2,800,000 sets of parsed-number fields and 400,000 integer_times_pow10 results. The independent tests use MPFR, libc and standard integer conversion.

## Reproduce

Run these commands from the project root. Use a separate output directory to retain the original measurements. The timing script runs both matrices by default. Set `MATRIX=integers` or `MATRIX=floats` to update just one.

```sh
# Rebuild the static site from the archived measurements
python3 bench/hint_histograms.py
python3 tests/benchmark_docs.py

# Apple M3 Max
OUT=build/new-hints sh bench/hint_matrix.sh native compatibility
OUT=build/new-hints sh bench/hint_matrix.sh wasmtime-simd wasmtime-swar

# Linux x86_64
OUT=build/new-hints taskset -c 2 sh bench/hint_matrix.sh native

# Collect the four target directories under build/new-hints before generating the site
python3 bench/hint_histograms.py build/new-hints build/new-docs
./fuzz --type int64 --seed 740 --count 20
./fuzz --type double --hint short_numbers,assume_round_to_nearest --seed 740 --count 20
```

The [timing driver](../../bench/hint_matrix.cpp), [generator](../../bench/fuzz_corpus.h), [summary script](../../bench/hint_report.py) and [compatibility checks](../../bench/compatibility.cpp) are kept outside the installed headers.
