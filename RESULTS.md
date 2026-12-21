# Independent parser measurements

For the shared C11 and C++20 core, see [the kernel comparison](KERNELS.md). The earlier C++20 measurements live in [results/independent](results/independent). [summary.csv](results/independent/summary.csv) gives paired speedups, Q1, median, Q3, ns per number and decimal GB/s. The SVGs have adjacent raw CSVs, including losing samples. Older data one level above describe the former prototype.

## Double vs fast_float 9.0.1

Each cell is the median of per-batch reference time divided by fff time, single / stream. Higher is faster. Single ends at the exact token boundary. Stream ends at the end of the corpus, even across timing batches.

| Input | [Apple M3 Max](results/independent/apple-double.svg) | [Intel GCC](results/independent/intel-gcc-double.svg) | [Intel Clang](results/independent/intel-clang-double.svg) |
|---|---:|---:|---:|
| Short decimals | 1.69 / 2.40 | 1.99 / 2.75 | 2.32 / 3.44 |
| Integer spellings | 1.24 / 1.75 | 1.30 / 1.94 | 1.57 / 2.56 |
| Explicit exponent | 1.46 / 1.72 | 1.94 / 2.11 | 1.61 / 1.99 |
| 17 digits | 1.41 / 1.45 | 1.21 / 1.46 | 1.35 / 1.55 |
| 1,024–2,047 fractional digits | 9.36 / 8.99 | 7.32 / 7.36 | 6.22 / 5.66 |
| Mixed | 1.38 / 1.80 | 1.40 / 1.71 | 1.44 / 2.05 |
| 1,048,576 short decimals | 1.76 / 2.61 | 1.99 / 2.75 | 2.36 / 3.51 |
| Shortest round trip | 1.09 / 1.14 | 1.53 / 1.49 | 1.15 / 1.20 |
| Natural Earth | 0.76 / 1.04 | — | — |

Selected absolute medians for streams, reference → fff in ns per number.

| Input | Apple | Intel GCC | Intel Clang |
|---|---:|---:|---:|
| Short | 17.82 → 7.34 | 26.94 → 9.80 | 28.36 → 8.26 |
| Exponent | 25.92 → 15.00 | 38.93 → 18.49 | 38.73 → 19.46 |
| 17 digits | 18.74 → 12.74 | 26.39 → 18.09 | 27.99 → 18.06 |
| Long | 542.31 → 60.55 | 793.26 → 108.67 | 650.91 → 114.56 |
| Mixed | 23.06 → 12.81 | 32.24 → 18.87 | 34.00 → 16.58 |
| Shortest | 18.35 → 16.17 | 30.14 → 20.34 | 28.84 → 24.23 |

The [controlled sweeps](results/independent/axes.svg) expose losses hidden by the aggregate. Apple drops to 0.79 / 0.87 with the point after the first digit, and 1.17 / 0.98 with 19 digits. Intel Clang reaches 0.94 / 0.90 with the point after digit 16. The sign, point position, exponent, digit count and total length sweeps use separate generated batches. The 17-digit position sweep holds the digit count fixed. These distributions can differ materially from uniformly varying the point.

Comparable 8.0.2 results are in the [Apple](results/independent/apple-v8.svg), [GCC](results/independent/intel-gcc-v8.svg) and [Clang](results/independent/intel-clang-v8.svg) runs. The new independent implementation gives up some of the old x86 short-only kernel's speed. On Intel Clang, short stream speedup over 8.0.2 was 4.93× in the prototype and 3.46× in the new build. These are separate runs. The current parser also handles exponents and longer tokens without restarting at the first byte.

## Other types and Wasm

* Binary32 mixed streams measured 1.35× on Apple, 1.45× on Intel GCC and 1.55× on Intel Clang. Binary32 shortest round trips gave 0.90 / 0.93, 1.64 / 1.81 and 1.16 / 1.23 respectively.
* The signed integer random64 streams gave 0.72×, 1.20× and 1.08×. Unsigned random64 streams gave 0.78×, 1.10× and 1.11×. On Apple, loading before resolving the minus helped small positive/negative mixtures and hurt large individual integers. Two packed octets reduced small-input costs but lost on random64. These experiments remain available as FFF_DIRECT_INT and FFF_PACKED_INT.
* [Chrome SIMD128](results/independent/wasm-chrome-simd.svg) short streams measured 1.58× and long streams 6.70×. Exponents, mixed, and shortest streams measured 0.88×, 0.86× and 0.59×. [Wasmtime SIMD128](results/independent/wasm-wasmtime-simd.svg) gave 1.18×, 5.65×, 0.71×, 0.86× and 0.74× respectively. The fused scientific tail improved shortest streams to 0.84× and 1.09×. It reduced Chrome short stream performance to 1.38×. SIMD128 remains the default where enabled. For Wasmtime single short inputs scalar SWAR measured 1.17× vs 0.78× for SIMD128.
* Both Wasm engines have losses on floats and integer inputs. For example, Chrome unsigned random64 streams measured 0.35×. Differences between repeated hot batches and the larger corpus are pronounced.

## Algorithm and assembly decisions

1. A scanner now returns the mantissa, stop and point. Carrying that state into a packed four-digit continuation improved the exploratory Apple 17-digit stream from roughly 0.9× to 1.35×. Runs of discarded digits are validated in vector blocks. For an ambiguous rounding interval the converter may inspect the digit spans again for an exact midpoint comparison.
2. [Mask and reduction trials](results/independent/search) combine intrinsics or explicit reduction with three stop computations. The two new assembly schedules use the first non-digit bit and a vector point mask. One removes the intersection of the lowest bit and the point mask. The other unions the non-point stops with all stops after the first. This removes the indexed load of the point byte. Apple's mixed stream went from 1.39× to 1.52× with the latter schedule in this sweep.
3. [Exponent and multiply trials](results/independent/tune) tested a signed two/three-digit shortcut, ARM CLZ/LSL/UMULH and Intel LZCNT/SHLX/MULX. GCC favored the explicit product with the signed shortcut for shortest strings. Apple instead reuses a bounded eight-byte word for both the remaining digits and exponent. This improved the Apple shortest stream from about 0.95× to 1.15× in the paired development builds.
4. [Sign trials](results/independent/sign) replaced a data-dependent sign branch. Clang's x86 path now uses VCVTSI2SD, VXORPD, VDIVSD. Its short stream dropped from 11.01 to 8.26 ns. GCC took about 14.88 ns with the explicit XOR schedule vs 9.80 ns with its original code. The floating rounding probe was left experimental. The default checks the control register directly.
5. In linked binaries, the default Apple and Intel Clang reference loops call the reference's fixed-format function. The fff loop inlines the normal path and calls the exact comparator on ambiguity. GCC inlines both normal paths. On Apple the inlined stream loop occupied about 3.2 KiB, compared with about 160 bytes for the reference loop excluding its callee. This code-size cost may matter to a larger application. [Apple](results/independent/apple-boundary.svg), [Intel GCC](results/independent/intel-gcc-boundary.svg) and [Intel Clang](results/independent/intel-clang-boundary.svg) also ran equal noinline wrapper tests. Both timed loops then call one wrapper per number. Clang tail-branches from the reference wrapper to the upstream parser. Short stream ratios were 2.51×, 2.55× and 2.90×. The main native double wins remained. No hardware port counters were collected.

## Method

Native builds used C++20, -O3, Apple Clang 21.0.0 with -mcpu=native on M3 Max or GCC 15.2.0 and Clang 21.1.8 with -march=native on a Core i9-9880H pinned to logical CPU 2. Frequency was uncontrolled. No fast math or padding. Only sources went to Linux. Apple Natural Earth used 126,923 JSON floating spellings extracted in order from hosq-bench, SHA-256 `e4383a92bb54b5d9ce6ddf4fe14b9b9feafe86c25871fa69450afb5287a74b20`.

Seeds 740 and 741 drive the input and the execution order. Each implementation pair uses one executable and identical compiler options. One warmup pass precedes nine randomized paired passes, five in most exploratory trials. Ordinary batches contain 4,096 numbers, long batches 64. The final geographic batch is shorter. A short decimal has 1–6 integer and 1–7 fractional digits. Mixed draws from short, integer spelling, exponent and 17 digits. Shortest inputs start from 65,536 finite uniformly sampled bit patterns per precision and use general-format to_chars outside the timer. Each must round trip to the original bits. Timing excludes generation, validation and I/O. The aggregate checksum includes bits, consumed length and ec. Rates exclude commas. Per-batch ratios need not equal ratios of medians.

Wasm was built with Emscripten 6.0.9-git and 128 MiB initial memory. Binaryen 133 emitted a warning that 132 was expected. Chrome 159.0.8154.113 headless and Wasmtime 50.0.0 on the M3 Max used identical standalone modules. The timer covers 32 passes per normal batch, 256 for long inputs and one for each 65,536-token batch of the million case. Shorter long-case timing produced zero readings in Chrome and was replaced. Repetition and timer granularity affect comparisons with native. Scalar, matched SWAR with SIMD enabled, hybrid, split-product and fused variants have separate CSVs. The float checksum differs across ABIs by 34 per range error. The report uses independent batch counts to normalize ERANGE 68 vs 34. All other signatures must match without correction.

## Validation and limits

MPFR 4.2.2 tested 200,000 random strings and 20,700 exact decimal midpoints and neighbors for **both** target precisions. Directed 4,096-bit bounds had to round to the same target bits. The native independent suite checked another 300,000 decimal inputs against libc for both widths and 1.2 million integer cases against integer charconv. Native runs included million-input differential tests, 193,728 protected-page cases per configuration, four rounding modes, and ASan + UBSan runs of 250,000 inputs. Linux Clang also ran libFuzzer for 500,000 iterations. Scalar and vector paths share rounding code, so differential fuzzing alone is not an independent proof. Both Wasm engines passed a million generated cases per primary scanner configuration under nearest rounding. AVX-512BW/VL was compiled and inspected with GCC and Clang only. AMD, other CPU generations and RISC-V remain unmeasured.
