# Measurements

All ratios are medians of paired fast_float 8.0.2 time divided by fff time. Larger is faster. Every pair uses the same compiler, target flags and input within one executable. Different variants are separate builds and runs. Compare absolute times as well as ratios since the reference changes between runs. [Full table](results/summary.csv) includes time and ratio quartiles plus decimal GB/s excluding delimiters. Each plot has a same-name CSV with every sample.

## Native double

Single / stream speedup. The final column uses the integer spelling of a number parsed into double. The integer API delegates to upstream.

| Platform and selected implementation | Short | 1,048,576 short | Mixed | Exponent | 17 digits | Integer |
|---|---|---|---|---|---|---|
| [Apple M3 Max, Apple Clang 21.0.0, NEON](results/arm64-clang-default.svg) | 1.92 / 2.93 | 1.96 / 3.04 | 0.98 / 1.16 | 0.92 / 0.95 | 0.93 / 0.93 | 1.34 / 2.53 |
| [Core i9-9880H, GCC 15.2.0, full 3](results/x86_64-gcc-default.svg) | 2.71 / 4.00 | 2.70 / 3.99 | 1.05 / 1.18 | 0.88 / 0.93 | 0.91 / 0.92 | 1.71 / 3.06 |
| [Core i9-9880H, Clang 21.1.8, full 3](results/x86_64-clang-default.svg) | 3.26 / 4.93 | 3.26 / 4.93 | 1.07 / 1.23 | 0.90 / 0.91 | 0.90 / 0.90 | 2.09 / 4.14 |

Natural Earth on Apple measured 1.21 / 1.51 across 126,923 floating tokens from hosq-bench. Extracted newline-delimited SHA-256 is `e4383a92bb54b5d9ce6ddf4fe14b9b9feafe86c25871fa69450afb5287a74b20`. Only source files went to the Linux machine. The long individual case (1,024–2,047 fractional digits) was near parity except for GCC single at 0.89. The unsuccessful prefix scan costs time on 17-digit and exponent inputs. This is particularly visible in [the length sweep](results/lengths.svg) at 16 bytes, including signs and points.

### Assembly experiment

Short decimals, single / stream. Each column includes the corresponding reference measurement. The default builds above are a separate rerun.

| Platform | Intrinsics | Partial asm | Full 1 | Full 2 | Full 3 | SWAR |
|---|---|---|---|---|---|---|
| M3 Max | 1.88 / 2.99 | 1.93 / 2.86 | 1.89 / 2.85 | 1.81 / 2.83 | 1.90 / 2.92 | [2.05 / 2.24](results/arm64-clang-swar.svg) |
| Intel GCC | 2.10 / 2.96 | 2.14 / 3.07 | 2.66 / 3.76 | 2.74 / 3.86 | 2.71 / 4.01 | [1.85 / 2.05](results/x86_64-gcc-swar.svg) |
| Intel Clang | 2.49 / 3.10 | 2.36 / 3.08 | 3.31 / 4.74 | 3.16 / 4.91 | 3.24 / 4.92 | [1.90 / 2.06](results/x86_64-clang-swar.svg) |

* The prototype delegated spans shorter than 16 bytes. Bounded overlapping reads made short single inputs viable. Splitting partial and full spans removes tail handling from the stream path. x86 uses two sign planes to avoid an index adjustment. ARM keeps one plane and adjusts indices with a vector add.
* Partial asm controls classification and reduction. Full 1 also handles input loads, sign, stops, exponent rejection, scale, destination and pointer. It computes the second stop after recognizing a point. ARM branches for the sign. x86 reads MXCSR and extracts two words separately.
* Full 2 computes both stops early. ARM moves the FPCR read earlier and uses FCSEL. x86 falls through on a full load, uses BLSR and TZCNT, and moves both halves through one GPR. Full 3 returns a floating register plus the pointer. x86 also uses two scalar rounding probes instead of the MXCSR stack slot.
* Linked disassembly showed ARM Clang's standalone probe reached RET before the fallback frame and call. The stream loop spilled three vector constants to the stack in full 2 and reloaded the result from the stack. Full 3 sent FDIV directly to D3 and FMOV to the checksum. The mask-to-stop chain still uses SHRN, FMOV, RBIT, CLZ before indexed loads. ARM showed no consistent gain over NEON.
* Intel Clang saved registers in the probe and called upstream only on failure. GCC outlined the parser in the standalone probe but embedded the block in the timed loop. In full 3, VDIVSD produced XMM3 in Clang's stream loop and GCC also used a register destination. The stream pointer depends on the stop search, independently of the subsequent multiply and division. The measurements support full 3 on this Intel CPU. No counters isolated the cost of any single instruction. GCC full 1 and 2 were as low as 0.72 for long single inputs.
* Full asm uses explicit scratch, condition-code and memory clobbers and early-clobber outputs. The guard test checks output neighbors, values live across the call, rounding mode, returned pointer and error. It exercises both sides of a protected page. This provides ABI regression coverage for the tested builds.

## WebAssembly on M3 Max

Emscripten 6.0.9-git, C++20, -O3, standalone WASI modules with 128 MiB initial memory. Binaryen 133 emitted a version warning (expected 132). Both engines passed the differential runs. Short decimal speedups are shown with absolute median fff ns/number in parentheses.

| Engine | SWAR scalar | SWAR with -msimd128 | SIMD128 | Hybrid |
|---|---|---|---|---|
| [Chrome 159.0.8154.113](results/wasm-chrome-hybrid.svg) | 1.29 / 1.29 (10.68 / 10.68) | 1.36 / 1.43 (10.68 / 10.68) | 1.20 / 1.74 (11.44 / 8.39) | 1.29 / 2.00 (11.44 / 8.39) |
| [Wasmtime 50.0.0](results/wasm-wasmtime-swar.svg) | 1.86 / 2.08 (7.83 / 8.21) | 1.87 / 2.03 (7.85 / 7.80) | 1.23 / 1.98 (12.55 / 8.75) | 1.76 / 1.95 (8.31 / 9.30) |

Chrome's clock quantization and shifting reference times matter. Hybrid and SIMD128 reached the same median time for short streams in Chrome. Scalar SWAR performed well in Wasmtime. The Chrome mixed stream measured 0.88 for scalar SWAR, 0.95 for SIMD and 1.05 for hybrid. Exponents fell to 0.68 for Chrome scalar SWAR streams. Results for repeated batches cannot predict cold parsing or an entire application's speedup.

The matched build forces SWAR under the same target flags as SIMD. Hybrid chooses SWAR for spans under 16 bytes. The earlier SIMD experiment marked original masked the low byte, multiplied it by ten and added the high byte. The final version uses a 16-bit multiply by 2561 and a shift. The measured difference was small relative to run variation.

## Method and scope

* Native builds used -std=c++20 -O3 and -mcpu=native on macOS or -march=native on Linux (logical CPU 2). Separate -march=x86-64 runs were near parity. No fast math. CPU frequency was uncontrolled.
* MT19937-64 seeds 740 and 741 control input and order. Each batch gets one warmup pair and nine timed pairs, with a randomized first implementation. Every token is validated before timing. The aggregate checksum includes value bits, errors and consumed distance. The summary generator checks matching signatures across runs.
* Single bounds end at each token. Stream bounds extend to the end of the entire comma-delimited corpus across timing batches. Short cases use 1–6 digits before and 1–7 after the point. Mixed draws from short, integer, exponent and 17-digit spellings. Signs vary. Ordinary native batches contain 4096 tokens, long batches 64 and the final geographic batch can be shorter.
* Wasm repeats each ordinary batch 32 times inside the timer with compiler barriers. The million case uses 65,536-token batches once. Counts and bytes in CSV refer to one pass. Times are normalized by passes and count. The last checksum is recorded. Chrome runs headless with a fresh profile. Each histogram uses shared bins for the same case and mode, overflow in the final bin.
* Native differential runs used one million generated inputs per principal variant plus edge cases. The four rounding modes are tested natively, only nearest in Wasm. Short valid decimals also use strtod as a secondary check. Guard tests cover 193,728 cases per run. Clang ASan + UBSan ran 250,000 inputs per native path. Linux libFuzzer ran 500,000 iterations each for intrinsics, partial asm and full 1–3. Apple Clang lacked the libFuzzer runtime.
* Both Wasm engines ran one million differential cases per variant. AVX-512BW/VL binaries compiled under GCC and Clang. Disassembly showed zero-masked VMOVDQU8 and VPCMPNLEUB. Execution on AVX-512, AMD, RISC-V and additional Apple or Intel generations remains unverified.
