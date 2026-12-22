# Kernel experiments

Install only [`include/fff/`](../../include/fff/). Its [dispatcher](../../include/fff/detail/config.h) selects the measured implementation for the target. The old experiment numbers identify historical benchmark rows. Defining them against the installed headers has no effect.

## How the defaults were chosen

Times below are medians in ns per conversion from the linked studies. Each comparison uses the same inputs within its study. A choice can favor one workload at the expense of another.

| Target | Decision | Measurements |
|---|---|---|
| Apple Silicon, Apple Clang with dot product | Schedule digit, point and exponent comparisons together in assembly for both precisions. Skip long runs with NEON and reuse the last validated bytes. | [M3 Max](../../results/mixed/README.md) mixed float fell from 16.88 to 11.85 and double from 15.62 to 11.92 across all parser changes. The [earlier point-only mask](../../ASSEMBLY.md) tied intrinsics on float. |
| Intel AVX2, Clang with Core i7 or Skylake tuning | Reuse the bounded signed-integer loads in the decimal scanner and test the first point and exponent in SIMD. | [i9-9880H](../../results/mixed/README.md) mixed float fell from 24.20 to 14.89 and double from 23.71 to 17.21. |
| Apple Silicon integers | Use the NEON sign mask for signed 64-bit input and SWAR for the other widths. | [Signed random64](../../results/integers/README.md) took 4.88 with the selected scanner and 5.18 with SWAR. SWAR won on wide input at 6.21 versus 8.11. |
| Intel AVX2, Core i7 or Skylake tuning | Clang splits signed 64-bit spans between XMM and YMM. GCC keeps the 16-byte signed scanner. Both use the wide unsigned path and intrinsic digit reduction. | [i9-9880H](../../results/intel-mid/README.md) seven digits fell from 6.933 to 5.322. Mixed rose from 5.869 to 5.912 in the same placement study. The [GCC comparison](../../results/intel-integers/README.md) shows why the reduction stays intrinsic. |
| Wasm SIMD128 | Start float with SWAR and double with SIMD. Use SWAR for the integer prefix. | On [Wasmtime](../../results/wasm-order/README.md) four mixed float conditions improved from 24.04–24.13 to 22.42–22.58 after separating visits to each batch. |
| Formatting | Use the four-digit lookup. Keep bounded stores for ordinary output and allow wider stores for the explicit overwrite API. | The [current output study](../../results/format/README.md) checks both APIs on successful parses. The [register study](../../results/format/registers/README.md) covers an earlier SIMD writer. |

The AVX-512 scanner is retained for compile and disassembly experiments. There is no AVX-512 hardware result behind a default. Other targets use the general vector, SWAR or scalar implementation according to their feature and byte-order macros.

The [function placement study](../../results/layout/README.md) covers inline and cold attributes, aligned kernels and the long-digit loops. Run `sh bench/experiments/layout/run.sh` for paired parser measurements in both link orders.

The [decimal tail study](../../results/decimal/README.md) covers the single shuffle table for both signs, 16–19 digit inputs, signed exponents and constant shifts for Intel rounding. Set `CXXFLAGS=-DBENCH_STREAM` to run each reader on all mixed inputs before switching. The summary preserves the original ratios and pairs reversed passes in `balanced_pct`.

## Reproduce a comparison

Run from the repository root. [headers.sh](headers.sh) copies the shared API and tables into a build directory together with the experimental files in [fff/](fff/). Those files preserve the candidates and selector logic from `0244dc9`. The earlier seven-digit writer keeps its [scale table](fff/format_scales.inc) here. The installed writer uses eight- and sixteen-digit blocks. Use the original revision for a fully frozen build if shared code changes later.

The scripts below prepare that tree automatically. In a paired study, `selected` compiles directly against the public headers. The legacy configuration names belong to the experiment tree. Keep new trial code here and move only the measured winner into the library.

```sh
# Apple Silicon
export CC=clang CXX=clang++ ARCH=-mcpu=native
sh bench/check-arm.sh
PHASE=final ROUNDS=15 python3 bench/schedule.py build/final
PHASE=integer PRECISION=int python3 bench/schedule.py build/integer
BATCHES=1000 ROUNDS=9 sh bench/format_regs.sh > build/registers.csv

# Intel Linux, using a pinned CPU
INT64_STUDY=1 ALIGN=1 CXX=clang++ taskset -c 2 sh bench/int_kernels.sh
# Wasm with Emscripten and Wasmtime
VARIANTS="simd swar hybrid" sh bench/wasm.sh
```

For a single historical candidate, use the path printed by the helper. For example, on Apple Silicon the following command tests the first-point mask used in the assembly study.

```sh
trial=$(sh bench/experiments/headers.sh build/manual)
clang -O3 -std=c11 -mcpu=native -I"$trial" -DFFF_STOPS=10 tests/masks.c -o build/manual/masks
build/manual/masks
```

| Archived selectors | Source and driver |
|---|---|
| `FFF_STOPS` 1–13, `FFF_ARM_ORDER`, `FFF_RUN64` 1–4, `FFF_CHAIN`, `FFF_WEIGHTED` | [ARM64](fff/arm64.h), [complete window](fff/chain.h), [tail](fff/decimal.h), [schedule search](../schedule.py) |
| `FFF_ASM`, `FFF_EXPERIMENTAL_ASM`, `FFF_MASK`, `FFF_WHOLE`, `FFF_BLOCK_ASM` | [x86-64](fff/x86_64.h), [full conversion](fff/whole.h), [matched C kernels](../kernels.sh) |
| `FFF_INT_KERNEL` 0–9 | [Prefix](fff/integer.h), [wide scanner](fff/integer64.h), [Intel comparisons](../int_kernels.sh). 0 is general, 1 SWAR, 2–3 NEON, 4–5 XMM, 6–8 YMM and 9 split. |
| `FFF_AVX512`, `FFF_WASM_HYBRID` | [Vector scanner](fff/vector.h), [Wasm comparison](../wasm.sh). AVX-512 needs BW and VL. |
| `FFF_WRITE_TRIAL` | [Register variants](format_variants.h), [output driver](../format_regs.sh) |

## Check a refactor

[compare.sh](compare.sh) emits the [same 18 C functions](api.c) with each default and compares the assembly files. Run this when moving code without changing the algorithms. An intentional optimization can change the output. Set `OUT` per run to retain listings.

```sh
CC=clang ARCH=-mcpu=native sh bench/experiments/compare.sh
CC=clang ARCH="-arch x86_64 -march=skylake" sh bench/experiments/compare.sh
CC=emcc ARCH=-msimd128 sh bench/experiments/compare.sh
```

At extraction all ten builds matched. Apple Clang covered native, Pure C, SWAR and portable ARM64, plus cross-builds for baseline x86-64, SSSE3 without AVX or BMI, Skylake and Zen 3. Emscripten covered SIMD128 and SWAR. Cross-compilation verifies code generation only.
