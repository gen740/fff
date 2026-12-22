# Decimal integer parsing on Intel AVX2

Intel Core i9-9880H, Linux, logical CPU 2, C++20, `-O3 -march=native`. Compiler versions were Clang 21.1.8 and GCC 15.2.0. Frequency was uncontrolled. These results apply to this processor. AMD has not been measured.

## Public API

This study compared the 16-byte AVX2 kernel with fast_float 9.0.1 on the same batches. See the [follow-up study](../intel-int64/README.md) for the current Clang int64 kernel and histograms. The ordinary decimal overload gave the following medians in ns per conversion. Each speedup is a median of paired ratios.

| Type | fff before | fff AVX2 | fast_float | Previous speedup | AVX2 speedup |
|---|---:|---:|---:|---:|---:|
| int32 | 12.762 | 6.6985 | 14.9985 | 1.201× | 2.240× |
| uint32 | 11.119 | 6.448 | 13.144 | 1.214× | 2.041× |
| int64 | 13.913 | 7.3065 | 17.734 | 1.307× | 2.435× |
| uint64 | 12.272 | 7.443 | 15.794 | 1.282× | 2.126× |

The [previous](before/summary.csv) and [16-byte AVX2](after/summary.csv) measurements came from separate runs. The reference timings also moved. Use the within-run comparison below to isolate kernel changes. Both API runs used seed 740 and identical [input counts](before/cases.csv). The archives retain the [old](before/times.csv.gz) and [new](after/times.csv.gz) batch times, including the advanced overload.

## What changed

The old integer scanner first advanced past a sign, checked the first digit, dispatched by the remaining length and looked up the diagonal of a table for decimal points. The [new scanner](../../include/fff/detail/parse/integer_prefix.h) keeps the sign in the input window.

* For 1–3 bytes it reads the first, middle and last byte. GCC on unsigned 32-bit values tests those bytes together with XOR and a SWAR range check, then weights the first digit by length. A sign or a non-digit uses the general short prefix logic, which masks duplicate bytes.
* For 4–16 bytes, `vpmaskmovd` reads only complete four-byte lanes from the front. An overlapping final word fills lane 3. A [generated shuffle](../../tools/shuffle.py) removes duplicates. For example, at length 11, the first two lanes hold bytes 0–7 and the last holds bytes 7–10. The shuffle keeps 0–7 and appends 8–10.
* A comparison finds the first non-digit. An accepted sign gets excluded from the stop mask. Unsigned saturating subtraction maps either sign to zero. Sliding a 16-byte read across 32 shuffle indices right-aligns the valid digits. The reduction forms two eight-digit values.
* For longer spans a full 16-byte load is safe. The [continuation](../../include/fff/detail/parse/integer.h) for 64-bit types uses a bounded overlapping word ending at the lesser of the supplied end and byte count 20. An earlier stop suppresses the continuation. Leading zeros and long overflows still consume the correct prefix. No padding is required.

## Matched kernels

Each row reports the median across five link orders. In each binary the [driver](../../bench/int_kernels.cpp) shuffles the implementations within each batch, checks their sums, discards a warmup and records nine rounds on 1,000 batches of 1,000 inputs. Times are medians in ns per conversion. Ratios are medians of paired times within a run, followed by the median across link orders. Selected is a separately compiled copy using the default flags. Code alignment can change its timings even when the instructions match a forced kernel.

| Compiler | Type | General | SWAR | AVX2 | ASM | Selected | AVX2 / ASM | General / selected |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| Clang | int64 | 13.514 | 12.346 | 7.165 | 7.302 | 7.528 | 1.001× | 1.799× |
| Clang | uint64 | 11.783 | 12.154 | 7.448 | 7.581 | 7.753 | 0.997× | 1.523× |
| Clang | int32 | 12.540 | 10.834 | 6.262 | 6.455 | 6.654 | 0.999× | 1.885× |
| Clang | uint32 | 10.944 | 10.054 | 6.062 | 6.206 | 6.290 | 1.002× | 1.742× |
| GCC | int64 | 14.430 | 13.065 | 7.681 | 7.820 | 7.660 | 0.983× | 1.885× |
| GCC | uint64 | 10.097 | 11.362 | 7.988 | 8.249 | 7.973 | 0.969× | 1.267× |
| GCC | int32 | 13.951 | 9.769 | 6.478 | 6.630 | 6.475 | 0.978× | 2.151× |
| GCC | uint32 | 9.416 | 9.188 | 5.393 | 6.185 | 5.383 | 0.872× | 1.748× |

The `all` rows use the full million inputs. Numeric groups select up to 12,000 complete inputs by digit count, excluding the sign. Outcomes select up to 100,000 complete, partial or out-of-range spans. Each group keeps its original input order and drops any incomplete final batch. The groups overlap with `all` and use different memory access patterns. The [summary](summary.csv) stores the median, p95 and paired ratios for each group and build.

The general scanner still wins for complete 16-digit signed 64-bit inputs on Clang (0.993×) and complete 1-, 2- and 3-digit unsigned 64-bit inputs on GCC (0.583×, 0.754× and 0.933×). An unrolled short-input candidate improved the individual groups but took about 12% more time on mixed unsigned 64-bit inputs in a smaller trial. The GCC unsigned 32-bit specialization improved both short and mixed inputs.

## Does inline assembly help?

The hand-written reduction uses two multiply-add stages, a pack, one more multiply-add and a single 64-bit transfer. A trial with GCC appeared to favor it for unsigned 64-bit integers by about 6.6% across five link orders. After an unrelated change to unsigned 32-bit conversion, the same operations gave a different result. Disassembly of the two GCC reductions showed a 16-byte difference in alignment padding. Rotating objects alone can leave functions at the same offset within a cache line.

For this test, the driver places every parsing function at the indicated byte offset modulo 64. The table gives the median paired ratio of AVX2 intrinsic time to ASM time on the full corpus. Ratios above 1 favor ASM.

| Compiler | Type | 0 | 16 | 32 | 48 | Median |
|---|---|---:|---:|---:|---:|---:|
| Clang | int64 | 1.002× | 1.002× | 1.001× | 0.999× | 1.002× |
| Clang | uint64 | 0.998× | 1.005× | 1.008× | 0.999× | 1.002× |
| Clang | int32 | 0.999× | 0.999× | 0.998× | 1.000× | 0.999× |
| Clang | uint32 | 0.999× | 1.000× | 1.002× | 1.002× | 1.001× |
| GCC | int64 | 1.055× | 0.965× | 1.035× | 0.949× | 1.000× |
| GCC | uint64 | 1.077× | 0.929× | 1.067× | 0.935× | 1.001× |
| GCC | int32 | 0.978× | 0.979× | 0.979× | 0.976× | 0.978× |
| GCC | uint32 | 0.861× | 0.900× | 0.875× | 0.938× | 0.888× |

GCC uint64 changes direction twice between the first three offsets. Clang ratios stay within 1% of parity across all four types. The default uses intrinsics on both compilers. The [benchmark script](../../bench/int_kernels.sh) builds the assembly and intrinsic reductions from the [experiment headers](../../bench/experiments/README.md). Inlining into a different caller can change instruction placement again.

## Reproduce

From the project root on the measured Linux x86-64 host, run each command separately. The script defaults to one link order. ROTATE=1 also moves the first kernel object to the end four times. ALIGN=1 inserts padding before each parser in compiler-generated assembly and runs four offsets. Each variant lives in a separate namespace so the linker cannot substitute another variant's inline functions.

```sh
for mode in ROTATE ALIGN; do
  env "$mode=1" CXX=clang++ OUT=build/int-study/clang taskset -c 2 sh bench/int_kernels.sh
  env "$mode=1" CXX=g++ OUT=build/int-study/gcc taskset -c 2 sh bench/int_kernels.sh
done
python3 bench/int_kernel_report.py build/int-study > build/int-study/summary.csv
MATRIX=integers OUT=build/new-hints taskset -c 2 sh bench/hint_matrix.sh native
```

The [Clang](clang/times.csv.gz) and [GCC](gcc/times.csv.gz) archives store nanoseconds per 1,000 conversions. Sibling files hold the additional link orders and controlled offsets. Run `python3 bench/int_kernel_report.py` to summarize the stored files. The public API benchmark also checks value bits, errors and stop positions per input before timing.
