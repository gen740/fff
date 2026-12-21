# Initial C11 kernel comparison

See [the updated assembly study](ASSEMBLY.md) for the current defaults. These measurements predate schedule 10.

On an Apple M3 Max with Apple Clang 21, the clearest win is scheduling the two digit masks in parallel. The current binary64 path uses a later version of that schedule. Binary32 uses intrinsics. This initial study used SWAR for integers. See the [new integer study](results/integers/README.md) for current defaults. Long tails use 64-byte NEON intrinsics. The [complete short-double assembly path](bench/experiments/fff/whole.h) is available in the benchmark suite.

## Matched C11 comparison

The following measurements use the same two-mask algorithm, fused decimal/exponent tail and 64-byte validation loop. Only the prefix mask implementation changes. Each entry is the median time per double in a stream. The last column is the median of the paired ratios, with the middle 50% in brackets.

| Input | Intrinsics, ns | Mask ASM, ns | Intrinsics / ASM |
|---|---:|---:|---:|
| Short | 7.47 | 7.02 | 1.064 [1.061, 1.065] |
| Exponent | 15.41 | 14.97 | 1.021 [1.020, 1.024] |
| 17 digits | 13.12 | 12.77 | 1.029 [1.025, 1.032] |
| Long | 44.92 | 43.62 | 1.025 [1.000, 1.053] |
| Mixed | 13.13 | 12.94 | 1.018 [1.015, 1.022] |
| Shortest round trip | 16.79 | 16.26 | 1.035 [1.027, 1.042] |

The [original ARM kernel](bench/experiments/fff/arm64.h) issues CMHI and CMEQ before narrowing both masks, then uses BIC, AND and ORR and two RBIT/CLZ pairs. In the matched intrinsic object, Clang places the first SHRN and RBIT before CMEQ. The resulting overlap is a plausible explanation. The measurements include code layout, register allocation and all other compiler effects. We did not measure hardware counters.

## What changes when more code is handwritten?

Median ns per streamed double. The full path tries short binary64 conversion including bounded loads, sign, scale, rounding-mode test and division. A miss enters the matched intrinsic implementation and repeats prefix work. The general-purpose default carries the prefix forward.

| Input | C SWAR | Original intrinsics | ASM classifier + reduction | Full short ASM | Default |
|---|---:|---:|---:|---:|---:|
| Short | 12.85 | 7.32 | 7.30 | 6.90 | 7.02 |
| Integer spelling | 11.75 | 7.59 | 7.59 | 6.59 | 7.29 |
| Exponent | 19.10 | 15.71 | 15.45 | 16.94 | 14.97 |
| 17 digits | 15.76 | 13.96 | 13.81 | 14.58 | 12.77 |
| Long | 124.02 | 60.55 | 60.55 | 45.58 | 43.62 |
| Mixed | 17.61 | 13.96 | 13.96 | 16.57 | 12.94 |
| Shortest | 21.82 | 20.90 | 20.76 | 17.80 | 16.26 |

* The 64-byte validator reduced long stream time from 60.55 to 39.71 ns with the original intrinsic prefix. With the same prefix, handwritten 64-byte validation took 43.62 ns. For single long values it took 31.25 vs 32.56 ns. Both variants emit three vector UMAX instructions and one UMAXV per block. Long batches contain just 64 tokens and have high variance.
* Switching from the original intrinsic prefix to the intrinsic two-mask prefix alone reduced mixed stream time from 13.96 to 12.96 ns. Most of that gain is available without assembly.
* SWAR won on streamed signed and unsigned random 64-bit integers at 11.14 and 9.00 ns, versus 12.16 and 9.78 ns for intrinsics. SWAR also won on short float streams at 13.30 vs 15.00 ns for the default. The default float path did better on mixed, 17-digit and long inputs.
* A separate C++20 run against fast_float 9.0.1 measured stream speedups of 2.49× short, 1.64× exponent, 1.40× 17 digits, 13.25× long, 1.76× mixed and 1.15× shortest. Natural Earth was 0.99×, signed random64 0.66× and unsigned random64 0.70×. The [symmetric noinline run](results/kernels/cpp/boundary.csv) measured 2.40× short and 13.03× long. These comparisons include algorithm changes and cannot isolate assembly.

## Method and reproduction

[bench/kernels.sh](bench/kernels.sh) builds one C11 object per kernel with the same -O3 -mcpu=native flags, then links them with a C++20 driver. Each timed call parses a whole batch. The driver shuffles kernel order for each batch and checks the checksum against the comparison parser outside timing. Single passes the exact token end. Stream passes the end of the corpus. The fixed generator and one warmup are shared, with 13 measured rounds, usually 16 batches per round. Inputs are reused and cache temperature can affect results.

[All C runs](results/kernels/apple) include [paired distributions](results/kernels/apple/summary.csv) and raw times for every variant. The reference column names the numerator of each ratio. The mask and stops pair uses a 16-byte tail. Matched and tuned use the 64-byte tail for floating point. For integers tuned selects SWAR. The [C++ comparison runs](results/kernels/cpp) have nine rounds. The optional geo file is extracted as described in [README](README.md).

```sh
export CC=clang CXX=clang++ ARCH=-mcpu=native
ROUNDS=13 sh bench/kernels.sh c-run build/geo.txt
python3 bench/kernels.py build/c-run
SUITES="double boundary float int uint" sh bench/suite.sh cpp-run build/geo.txt
otool -tv build/c-run/double-matched.o
otool -tv build/c-run/double-tuned.o
```

The [C tests](tests/c_api.c) cover 100,000 generated decimals per configuration, both precisions, signed and unsigned limits, partial parses and non-digit placement. Nine native configurations passed those tests and 198,552 protected-page cases each, including both ends of the page under four rounding modes. The shared converter passed MPFR on 220,700 decimals for both precisions. The full short path and the default each passed one million differential inputs. Wasmtime passed the C tests and one million C++ differential inputs each with SIMD128 and portable C. The current x86-64 and AVX-512 kernels have compilation and disassembly checks only. Historical Intel timings predate this port.
