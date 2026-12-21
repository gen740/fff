# When to use short_numbers

On an Apple M3 Max, the largest gains came from short tokens with unpredictable lengths. The ordinary double parser won on fixed shapes and on short tokens followed by more input. The hint adds a validation step that can fail, so it also costs time on short exponents and partial matches.

Median ns per number over 720 batch samples per row. The speedup column uses the median of paired ordinary / hinted fff times. It can differ from the ratio of the two median times.

| Target | Type | Input | fast_float | fast_float hinted | fff | fff hinted | Speedup |
|---|---|---|---:|---:|---:|---:|---:|
| ARM64 | double | 1–8 bytes | 14.79 | 7.45 | 7.51 | 4.55 | 1.69× |
| ARM64 | float | 1–8 bytes | 14.65 | 7.62 | 8.93 | 4.19 | 2.12× |
| ARM64 | double | 8 digits | 5.56 | 4.50 | 2.99 | 4.23 | 0.71× |
| ARM64 | float | 8 digits | 9.29 | 11.75 | 14.66 | 4.10 | 3.58× |
| ARM64 | double | ddd.dd | 4.77 | 4.79 | 3.23 | 4.19 | 0.78× |
| ARM64 | double | exponent | 16.42 | 17.59 | 12.36 | 13.38 | 0.92× |
| ARM64 | double | stream | 16.69 | 16.82 | 3.46 | 3.67 | 0.94× |
| Wasmtime SIMD | double | 1–8 bytes | 16.30 | 11.02 | 11.54 | 5.00 | 2.29× |
| Wasmtime SIMD | float | 1–8 bytes | 16.52 | 11.77 | 13.15 | 4.88 | 2.67× |
| Wasmtime SIMD | float | stream | 19.66 | 20.98 | 7.31 | 20.66 | 0.35× |
| Wasmtime SWAR | double | 1–8 bytes | 16.02 | 10.87 | 11.16 | 5.14 | 2.18× |
| Wasmtime SWAR | float | 1–8 bytes | 16.11 | 11.60 | 12.58 | 4.81 | 2.61× |

## Inputs and controls

The [driver](../../bench/short_numbers.cpp) compares fff and fast_float 9.0.1 with and without the C++ hint. The result includes the bit pattern, error and stop offset. It checks each input before timing and each batch checksum during timing. All four parsers use the same data and a separate noinline function per batch. Each invocation shuffles batches and implementation order using seed 741. Input generation and checking individual conversions occur outside the timer.

* The variable-length sets sample total byte lengths uniformly in the specified interval with seed 740. A leading minus is possible from two bytes. An internal point is possible when at least three bytes remain after the sign. Leading zeros are allowed.
* The fixed shapes use eight random digits or three digits, a period and two digits. The repeating set cycles through 0, 1.0, 0.75 and -2.
* Exponents append an e and a digit to a 3–6 byte mantissa. Partial inputs append an exclamation mark to a 1–7 byte token. Mixed inputs use the [typed performance generator](../../bench/fuzz_corpus.h).
* Stream uses exactly the same numbers as the 1–8 byte set with a comma after each. Only the end pointer changes to the end of the entire buffer. These calls exercise the fallback. The times exclude any work needed to find the end of a token in a real application.

Each run uses 65,536 inputs per case, 16 batches of 4,096, one warmup and 15 timed rounds. Three process runs reuse the same seeds. The summary files include p50, p95 and paired speedups. Each raw row records four times in ns per number.

| Build | Summary | Raw distribution |
|---|---|---|
| Apple Clang 21.0.0 | [ARM64](arm64/summary.csv) | [CSV.gz](arm64/times.csv.gz) |
| Wasmtime 50.0.0 with SIMD128 | [Wasm SIMD](wasmtime-simd/summary.csv) | [CSV.gz](wasmtime-simd/times.csv.gz) |
| Wasmtime 50.0.0 without SIMD128 | [Wasm SWAR](wasmtime-swar/summary.csv) | [CSV.gz](wasmtime-swar/times.csv.gz) |

The Wasm builds used Emscripten 6.0.9. It warned that Binaryen 133 was installed and 132 was expected. Both modules passed the per-input checks and the separate million-input fuzz runs.

## Reproduce

Run from the project root. Use a separate output directory for new measurements.

```sh
mkdir -p build/short
clang++ -std=c++20 -O3 -mcpu=native -Iinclude bench/short_numbers.cpp -o build/short/arm64
for run in 1 2 3; do
  build/short/arm64 > build/short/arm64-$run.csv
done
python3 bench/short_numbers.py build/short/arm64-results build/short/arm64-*.csv

for mode in simd swar; do
  flags=""
  if [ "$mode" = simd ]; then flags="-msimd128"; fi
  em++ -std=c++20 -O3 -Iinclude -sINITIAL_MEMORY=134217728 $flags \
    bench/short_numbers.cpp -o build/short/$mode.wasm
  for run in 1 2 3; do
    wasmtime -C cache=n build/short/$mode.wasm > build/short/$mode-$run.csv
  done
  python3 bench/short_numbers.py build/short/$mode-results build/short/$mode-*.csv
done
```
