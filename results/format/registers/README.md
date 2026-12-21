# Register allocation in the floating-point writer

This is a historical measurement of the previous block writer. Its scale-by-100 shift and permission to write into unused buffer space have since been removed. Current [measurements](../README.md) include the cost of preserving the suffix. This study measures the entire conversion of a float or double to its shortest text. The integer input set consists of integral floating-point values.

## What changed

On the i9-9880H, Clang narrowed the count for the common two-decimal path to eight bits. Its subtraction computes the right shift count, but the next instruction reads a full register. The partial write can introduce a dependency on the old register contents. Compare the generated sequences for the same arithmetic.

```asm
# Updated intrinsics
movb    $-108, %r9b
subb    %dil, %r9b
shrxq   %r9, %rsi, %rdx

# Selected
movl    $148, %ecx
subl    %edi, %ecx
shrxq   %rcx, %rsi, %rdx
```

The full-width count accounts for nearly all of the gain beyond the updated intrinsics. We tested seven named outputs. The small difference between `wide` and `selected` below is sensitive to code placement. The selected Clang/BMI2 path binds the early-clobber count to `ecx` only for binary32, leaving shifts and vector scheduling to the compiler. The low-lane input eliminates a shuffle. Multiplying by 6554 and taking the high half gives the tens digit for 0 through 99.

| Intel input | Original intrinsics | Updated intrinsics | Full width, free register | Full width, ecx |
|---|---:|---:|---:|---:|
| float cents | 11.140 | 10.288 | 7.072 | 7.077 |
| float integer | 11.133 | 10.289 | 7.074 | 7.079 |
| float mixed | 15.313 | 14.045 | 12.939 | 12.904 |
| float bits | 13.766 | 13.232 | 13.192 | 13.137 |

For the decimal point, changing the address argument from a register to a 16-byte `"m"` operand folds the index into `vpshufb`. Clang achieves this directly with the selected intrinsic. With the original arithmetic, Intel float mixed went from 17.946 ns for plain assembly to 17.384 ns with fixed registers, 16.695 ns with memory addressing and 17.377 ns with both. None of those four matched the 15.313 ns intrinsic baseline.

On the M3 Max, the selected NEON block uses `v0` for the digits, `v1` for the quotient and a single vector of four coefficients. The `"x"` constraint allows halfword lane addressing. `sqdmulh` with 3277 computes the tens digit without a separate shift. The mask lookup stays intrinsic. The C++ and C code only binds registers at the assembly operands.

On ARM64, original intrinsics, updated intrinsics and selected assembly took 3.750, 3.708 and 3.625 ns for float cents. Mixed float took 7.917, 7.875 and 7.875 ns. Random double was sensitive to code placement. The selected loop took 6.334 ns against 6.125 ns with updated intrinsics. Its identical assembly control `packzero`, linked at a different address, took 6.084 ns. All three functions started on 64-byte boundaries. These differences limit what can be attributed to named registers.

## Check in the two-library benchmark

This separate build compares the fff medians from the [Żmij harness](../README.md) with [three additional runs](controls/summary.csv) compiled with `-DFFF_INTRINSICS`. The columns are ns per value, with 27,000 observations per column. The two fff builds ran in separate processes. Their medians are unpaired.

| Type | Input | M3 Max intrinsic | Selected | i9-9880H intrinsic | Selected |
|---|---|---:|---:|---:|---:|
| float | bits | 6.834 | 6.834 | 12.855 | 12.842 |
| float | cents | 3.709 | 3.625 | 10.428 | 7.247 |
| float | integer | 3.708 | 3.583 | 10.428 | 7.255 |
| float | unit | 5.750 | 5.792 | 11.490 | 11.456 |
| float | mixed | 7.917 | 7.875 | 13.339 | 12.014 |
| double | bits | 5.833 | 5.750 | 14.521 | 14.499 |
| double | cents | 3.750 | 3.667 | 7.275 | 7.262 |
| double | integer | 3.750 | 3.667 | 7.279 | 7.294 |
| double | unit | 5.584 | 5.625 | 13.118 | 13.052 |
| double | mixed | 7.709 | 7.625 | 13.045 | 13.070 |

## Reproduce the register sweep

The [driver](../../../bench/format_regs.cpp) measures one million values per type and input set, in batches of 1,000 values with one warm-up and nine measured passes. Each variant receives the same batch. The driver shuffles both batches and variant order, checks output bytes against the standard library before timing and checks the sum of lengths during each pass. It uses the same 48-byte slots for each variant. The input sets follow the [Żmij comparison](../README.md) with `point` replacing `identical`. The extra set uses `1 + (rng() % 1000000) / T(37)` to exercise decimal point insertion.

[ARM64 measurements](arm64.csv.gz) and [Intel measurements](x86_64.csv.gz) contain nanoseconds per batch. The [summary](summary.csv) gives median and p95 ns per conversion and medians of paired ratios. Each ratio divides the indicated baseline time by the variant time. Above 1× favors the variant.

- `intrinsic` uses the initial block writer, including multiply by 205 followed by a shift. `intrin_new` builds the [archived SIMD writer](../../../bench/experiments/fff/format_kernel.h) with `FFF_INTRINSICS`. `selected` uses the default header. These baselines already include the decimal algorithm and differ from the older repository revision.
- `plain`, `fixedreg`, `memaddr` and `both` change only assembly register assignment and mask addressing. `mulhi` switches to high multiply using intrinsics.
- On Intel, `low` adds low-lane placement. `fence` requires a full register with an empty assembly operand. `wide` explicitly computes the 32-bit shift count. `reg_*` binds it to the indicated register.
- `packed` uses one NEON coefficient vector or AVX2 memory operands for the multiplications. Intel also uses the low lane and full-width count. `packpin`, `packhigh` and `packzero` start allocating vector outputs at register 1, 12 and 0 respectively.

The archived results include the old shift-count variants. The current benchmark omits those variants because the short path no longer uses that shift. The [build script](../../../bench/format_regs.sh) assembles each listing again, links the resulting objects and leaves the listings under `build/format-regs`. Trial implementations live in a temporary copy of the headers. The shipped writer has no dependency on the trials. The machines and compilers match the [two-library comparison](../README.md).

```sh
mkdir -p build
ARCH=-mcpu=native sh bench/format_regs.sh > build/arm64.csv
# On the Intel host
ARCH=-march=native AFFINITY="taskset -c 3" sh bench/format_regs.sh > build/x86_64.csv
python3 bench/format_regs_summary.py results/format/registers/*.csv.gz
# For controls using the archived SIMD writer, run the Żmij driver with
# FFF_INCLUDE pointing to this directory and -DFFF_INTRINSICS in ARCH.
export FFF_INCLUDE=$(sh bench/experiments/headers.sh build/controls)
python3 bench/zmij_summary.py results/format/registers/controls/*.csv.gz
```
