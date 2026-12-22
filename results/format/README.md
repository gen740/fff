# Writing numbers with to_chars

## Values from the parsing benchmark

The [primary benchmark](../../bench/format_fuzz.cpp) replays the same one million generated strings per input profile as the parsing measurements, with seed 740. The writer gets the exact typed result of each successful `fff::from_chars` call, in order, including repeated values, signed zero and successful prefixes. Both writers receive the same values. Only the output loops are timed.

Each row shows the median of 9,000 paired ratios of reference time to fff time. **Above 1× favors fff.** Open the [offline histograms](../../docs/benchmarks/format.html) for absolute times, p95s and batch medians. The [summary CSV](../../docs/benchmarks/format.csv) includes separate single-translation-unit controls for both native hosts.

| Input | Values written | Includes prefixes | Reference | M3 Max | i9-9880H | Wasmtime SIMD | Wasmtime SWAR |
|---|---:|---:|---|---:|---:|---:|---:|
| float | 950,048 | 104,145 | Żmij 1.2 | 1.055× | 1.066× | 1.443× | 1.210× |
| double | 949,873 | 133,501 | Żmij 1.2 | 1.064× | 1.303× | 1.695× | 1.526× |
| int32 | 950,326 | 134,702 | std::to_chars | 3.362× | 2.513× | 2.446× | 2.457× |
| uint32 | 949,860 | 152,463 | std::to_chars | 2.864× | 2.124× | 2.096× | 2.096× |
| int64 | 950,215 | 157,226 | std::to_chars | 2.757× | 2.146× | 2.064× | 2.012× |
| uint64 | 949,943 | 170,721 | std::to_chars | 2.520× | 1.836× | 1.873× | 1.864× |
| float short | 1,000,000 | 25,115 | Żmij 1.2 | 1.470× | 1.273× | 1.534× | 1.168× |
| double short | 1,000,000 | 25,115 | Żmij 1.2 | 1.182× | 1.590× | 1.773× | 1.450× |

The median favors fff in all 32 comparisons with both seed 740 and [seed 42](fuzz/seed42.csv). These counts cover four targets and eight input profiles. The two single-translation-unit builds are separate controls.

### Mixed floating-point results

Times are median nanoseconds per value for ordinary `to_chars` with seed 740. The last column counts strictly faster fff batches across all 9,000 timed pairs. The ratios use matched times within each pair, so they can differ from the quotient of the two medians.

| Target | Type | Żmij | fff | Ratio, seed 740 | Ratio, seed 42 | Wins, seed 740 |
|---|---|---:|---:|---:|---:|---:|
| M3 Max | float | 6.040 | 5.721 | 1.055× | 1.051× | 8,407 |
| M3 Max | double | 7.895 | 7.372 | 1.064× | 1.069× | 7,212 |
| i9-9880H | float | 12.437 | 11.667 | 1.066× | 1.075× | 8,856 |
| i9-9880H | double | 20.430 | 15.686 | 1.303× | 1.285× | 8,988 |
| Wasmtime SIMD | float | 14.357 | 9.925 | 1.443× | 1.492× | 8,949 |
| Wasmtime SIMD | double | 23.835 | 14.110 | 1.695× | 1.667× | 8,969 |
| Wasmtime SWAR | float | 14.771 | 12.074 | 1.210× | 1.248× | 8,655 |
| Wasmtime SWAR | double | 24.054 | 15.838 | 1.526× | 1.501× | 8,930 |

In the single-translation-unit controls, the mixed float and double ratios were 1.052× and 1.083× on the M3 Max, and 1.107× and 1.286× on the i9. These results apply to the parsed values and independent 48-byte output slots used here.

The wider decimal blocks favor mixed inputs. Against the archived seed 740 report at `46b9784`, short Wasmtime SWAR times rose from 9.583 to 10.625 ns for float and 10.500 to 11.875 ns for double. The short Intel double ratio fell from 1.760× to 1.590× even though fff time fell from 13.211 to 12.807 ns. Żmij time fell more, from 23.300 to 20.354 ns. These historical comparisons span separate runs.

### Register use on Apple Silicon

On the M3 Max, the [intrinsics-only control](registers/arm64-intrinsics.csv) took 11.211 ns for mixed float and 14.504 ns for mixed double with seed 740. The default build took 5.721 and 7.372 ns. With seed 42 the corresponding times were 11.217 and 14.348 ns for the control and 6.171 and 8.306 ns for the default.

Both builds use NEON byte shuffles. With `FFF_INTRINSICS`, Apple Clang 21 emitted conditional branches at lengths 16, 8, 4 and 2 in the double loop. The default build uses inline assembly constraints to retain the selected store addresses in registers. Clang emitted `csel` at those thresholds. The default also loads reciprocal constants with assembly. This comparison measures the combined effect of those changes.

To repeat the control on Apple Silicon, run the following for both seeds and compare the ordinary writer medians with the corresponding default runs.

```sh
for seed in 740 42; do
  out="build/intrinsics-$seed"
  ARCH="-mcpu=native -DFFF_INTRINSICS" SEED="$seed" OUT="$out" sh bench/format_fuzz.sh native
  python3 bench/format_histograms.py "$out/arm64.csv.gz"
done
```

### Checking linker layout on Apple Silicon

The timing tables above describe the archived runs before this layout change. On the M3 Max with Apple Clang 21, we linked two copies of the same short float writer in separate namespaces. At `0dc794d`, the first copy took 5.417 ns and the second 4.209 ns per value. Reversing the object order gave 4.250 and 5.417 ns for those same copies. The source and input stream stayed the same. The figures are medians over three runs, each with 150 batches of 1,000 short inputs and six timed passes at seed 740.

The current writer aligns the scale and prefix tables to 16 bytes and gives each point mask its own 32-byte aligned row. The two copies then took 4.083 and 4.083 ns in the first order and 4.292 and 4.292 ns in reverse order. An order file also moved individual symbols, which can change neighboring addresses. These checks measure the effect of layout on this executable. They do not establish one cache-level cause or a fixed speedup in other applications. No custom linker flags are required.

### Inputs and timing

The [generator](../../bench/fuzz_corpus.h) chooses a digit count before generating digits. The distribution of formatted lengths can change due to rounding, notation and early stops. Short uses the `short_numbers` input stream. The sign and rounding hints do not change the stream. There are no output hints. This workload samples values reachable from the generated decimal strings. The separate random-bit experiment below covers other IEEE values.

Batch *b* contains the successes among the original 1,000 strings starting at offset *b* × 1,000. Range errors and invalid inputs contribute no placeholder or output operation. We divide each elapsed time by the **actual number written** in that batch. Every batch gets one warm-up and nine measured passes with randomized batch and writer order. Each writer has separate 48-byte slots. The [raw files](fuzz/) contain batch totals in nanoseconds, output byte counts, differing spellings and parser outcomes. Files ending in `-one` compile both implementations in a single translation unit.

Before timing, the driver checks the parsed bits, error code and stopping position against `std::from_chars`. It compares fff output with `std::to_chars` byte for byte, then parses both outputs back to the same bits. Different valid spellings are retained. For example, 30,915 of the 950,048 ordinary float results differ between fff and Żmij. The driver checks each timed loop's total length against the expected total for that writer.

The validation loop fills both slots with a sentinel. On the M3 Max, Żmij 1.2 changed at least one byte in the unused suffix for 939,490 mixed floats and 916,510 mixed doubles. fff changed none. These observations apply to the public APIs with 48-byte slots. We include no extra copies in either timed loop.

### Replay

```sh
./fuzz --type float --seed 740 --count 20 --to-chars
./fuzz --type int64 --seed 740 --skip 253 --count 1 --to-chars
./fuzz --type double --hint short_numbers --seed 740 --count 20 --to-chars
sh bench/format_fuzz.sh native
SINGLE_TU=1 sh bench/format_fuzz.sh native
sh bench/format_fuzz.sh wasmtime-simd wasmtime-swar
python3 bench/format_histograms.py build/format-fuzz/*.csv.gz
SEED=42 OUT=build/hold sh bench/format_fuzz.sh native
SEED=42 OUT=build/hold sh bench/format_fuzz.sh wasmtime-simd wasmtime-swar
# Rebuild the offline page from all six archived result files.
python3 bench/format_histograms.py
python3 tests/format_fuzz.py
```

Native builds use the compilers below. On Intel, set `AFFINITY="taskset -c 3"`. The two Wasmtime 50.0.0 builds run on the M3 Max with Emscripten 6.0.9 and either `-msimd128` or `-DFFF_SWAR`. The page generator checks batch counts and output sizes across all builds and compares the parser outcomes with the [original matrix](../hints/).

## to_chars_overwrite

The opt-in writer can use the remaining space after the output for wide stores. We timed all three writers on the same successful parses with separate 48-byte slots. The driver checks that both fff variants produce identical text and lengths before timing. It inserts the overwrite call at a random position in each pair, preserving the original order of batches and the relative order of the other two writers.

Each entry is the median of 9,000 paired times for **ordinary fff divided by overwrite fff** with seed 740. Above 1× favors overwrite. The [summary CSV](overwrite/summary.csv) includes absolute times, p95s, ratios against Żmij or the standard library, and the repeat with seed 42. The [compressed batch records](overwrite/) are for seed 740. The `overwrite_position` column starts at zero.

| Input | M3 Max | i9-9880H | Wasmtime SIMD | Wasmtime SWAR |
|---|---:|---:|---:|---:|
| float mixed | 1.169× | 1.159× | 1.139× | 1.186× |
| double mixed | 1.248× | 1.310× | 1.178× | 1.196× |
| int32 | 1.458× | 1.506× | 1.296× | 1.295× |
| uint32 | 1.452× | 1.548× | 1.287× | 1.300× |
| int64 | 1.196× | 1.175× | 1.169× | 1.167× |
| uint64 | 1.153× | 1.163× | 1.163× | 1.165× |
| float short | 1.333× | 1.344× | 1.240× | 1.298× |
| double short | 1.407× | 1.389× | 1.254× | 1.262× |

Overwrite leads both ordinary fff and the reference in all 32 median comparisons on each seed. These timings measure independent output slots. Appending fields to a shared buffer can change the cost of overlapping stores.

```sh
OVERWRITE=1 sh bench/format_fuzz.sh native wasmtime-simd wasmtime-swar
OVERWRITE=1 SEED=42 OUT=build/overwrite42 sh bench/format_fuzz.sh native wasmtime-simd wasmtime-swar
python3 bench/format_histograms.py --overwrite build/format-overwrite/*.csv.gz build/overwrite42/*.csv.gz
```

## Earlier synthetic comparisons with Żmij

The synthetic and standard library tables below record an earlier implementation that could write beyond the returned pointer inside the supplied buffer. Use the replay measurements above for the current writer. The older register allocation experiments used a fixed scale of 100.

The [driver](../../bench/zmij.cpp) calls the default, bounded C++ `to_chars` of fff and [Żmij v1.2](https://github.com/vitaut/zmij/releases/tag/v1.2). Each cell uses 1,000,000 inputs, 1,000 per batch, nine passes and three runs. Times are median ns per value. The ratio is the median of 27,000 paired Żmij times divided by fff times. **Above 1× favors fff.** A ratio can differ from the quotient of the two medians.

| Input | Type | M3 Max Żmij | fff | Ratio | i9-9880H Żmij | fff | Ratio |
|---|---|---:|---:|---:|---:|---:|---:|
| bits | `float` | 5.417 | 6.834 | 0.793× | 12.114 | 12.842 | 0.944× |
| bits | `double` | 5.917 | 5.750 | 1.035× | 15.262 | 14.499 | 1.048× |
| identical | `float` | 5.417 | 6.583 | 0.827× | 12.159 | 12.206 | 0.996× |
| identical | `double` | 5.917 | 5.667 | 1.044× | 15.267 | 14.357 | 1.059× |
| cents | `float` | 5.416 | 3.625 | 1.518× | 12.106 | 7.247 | 1.671× |
| cents | `double` | 5.666 | 3.667 | 1.539× | 14.390 | 7.262 | 1.990× |
| unit | `float` | 5.333 | 5.792 | 0.916× | 12.038 | 11.456 | 1.050× |
| unit | `double` | 5.708 | 5.625 | 1.015× | 14.476 | 13.052 | 1.108× |
| integer | `float` | 5.333 | 3.583 | 1.500× | 12.049 | 7.255 | 1.661× |
| integer | `double` | 5.666 | 3.667 | 1.546× | 14.465 | 7.294 | 1.988× |
| mixed | `float` | 5.375 | 7.875 | 0.683× | 12.121 | 12.014 | 1.009× |
| mixed | `double` | 7.583 | 7.625 | 0.995× | 16.096 | 13.070 | 1.232× |

Small integer-valued floats and multiples of 0.01 benefit most. Żmij leads on random binary32 on both machines and mixed binary32 on the M3 Max. In the Intel mixed binary32 case the small 1.009× advantage reverses to 0.933× when the optimizer sees both implementations in one translation unit. Mixed binary64 remains ahead on Intel in both builds (1.232× and 1.188×). On the M3 Max mixed binary64 is within 1% in both builds.

The [register allocation study](registers/README.md) separates changes to the SIMD arithmetic, register width, named outputs and addressing modes. It includes a second comparison using `FFF_INTRINSICS`.

### Inputs and checks

- **bits** draws finite IEEE bit patterns from MT19937-64 with seed 740. The two APIs select different notation for 74,045 floats and 8,684 doubles out of a million. For example, fff writes `1e-04` where Żmij writes `0.0001`.
- **identical** starts with the same stream, keeps only byte-identical outputs and continues until it has a million. It skips 79,954 floats and 8,766 doubles. This changes the distribution, so both rows are shown.
- **cents** divides integers from −10,000,000 to 10,000,000 by 100 in the destination type. **unit** draws from [0, 1) in steps of 2⁻²⁴ or 2⁻⁵³. **integer** converts integers from −10,000 to 10,000 to the indicated floating type. All three sets produce identical text.
- **mixed** chooses between bits, cents, unit and integer independently with equal probability per value. Outputs differ on 18,666 floats and 2,174 doubles.

Before timing, fff must match `std::to_chars` byte for byte, and both libraries must round-trip through `std::from_chars` to the original bits. The driver checks each timed batch's length checksum against its own precomputed total. Each writer gets a separate array of 48-byte slots. This also accommodates Żmij's 34-byte direct double writer. Neither writer has to copy from a temporary due to insufficient capacity.

### Measurement and reproduction

Each run includes one untimed warmup. The harness shuffles the batch order before every pass and randomizes the first writer in each pair. It uses the steady clock, excludes generation and validation, and records nanoseconds for the entire batch. Both loops are noinline and expose their output buffers to the compiler. Both builds use C++20, `-O3 -DNDEBUG` and native CPU flags.

The [summary CSV](zmij/summary.csv) gives p50, nearest-rank p95, paired ratios, wins and ties. [Raw CSV archives](zmij/) contain each batch pair. The main table pools all three `runN` sweeps per CPU. Files marked `one` test a single translation unit with the Żmij implementation visible to the optimizer. The default links the release's separate translation unit. Files marked `before` use fff headers at `12cf7dd` with the current driver. These controls have one sweep each and are excluded from the pooled rows.

- Apple M3 Max, Apple Clang 21.0.0, `-mcpu=native`.
- Intel Core i9-9880H, Linux Clang 21.1.8, `-march=native`, pinned to logical CPU 3.

The first command fetches the pinned release under `build/zmij`. Set `ZMIJ_DIR` to use an existing checkout. Żmij is only needed for this benchmark.

```sh
export CXX=clang++ ARCH=-mcpu=native
host=arm64
# Linux Intel test settings
# export ARCH=-march=native AFFINITY="taskset -c 3"
# host=x86_64
mkdir -p build/format
for run in 1 2 3; do
  sh bench/zmij.sh > "build/format/$host-run$run.csv"
done
SINGLE_TU=1 sh bench/zmij.sh > "build/format/$host-one.csv"
mkdir -p build/format/old
git archive 12cf7dd include/fff | tar -xf - -C build/format/old
FFF_INCLUDE=build/format/old/include sh bench/zmij.sh > "build/format/$host-before.csv"
python3 bench/zmij_summary.py build/format/*.csv
python3 bench/zmij_summary.py results/format/zmij/*.csv.gz
```

## How the current writer works

The [C and C++ core](../../include/fff/detail/format/floating.h) uses block stores on little-endian systems when the caller provides 19 bytes for binary32 or 27 bytes for binary64. Smaller buffers work when the result fits. Ordinary `to_chars` changes only the bytes in `[first, result.ptr)`. The overwrite variant shares its rounding and notation logic and may use the rest of the range for packed digits and the exponent. A failed write leaves the whole buffer intact in both modes.

Decimal integers split into blocks of eight digits. Two lookups of four digits each produce a block. The prefix length determines which one-, two- and four-byte stores fit. Stores that would cross the end of the result go to a local variable. Full blocks cover any overlap. The Intel implementation uses conditional moves to select addresses. This avoids unpredictable branches in the measured Clang build.

1. For binary32 integers with spacing from 1 to 64, emit the integer directly unless it is within 64 of a multiple of a million. Near those multiples a shorter scientific spelling might round to the same value.
2. For common binary exponents, fit the decimal into 8 or 16 digits. The [fixed writer](../../include/fff/detail/format/fixed.h) stores half of the exact multiplier `T = 2^(64+e) × 10^k`. The high word of `(2m + 1) × (T/2)` gives the candidate decimal integer directly. A low word below T means the grid contains a valid decimal. For binary32 the low 32 bits of every half step are zero, so Wasm and portable builds can use one 64-bit product. Subtracting the significand from a precomputed threshold gives the number of leading zeros to skip in parallel with the multiply.
3. If the grid misses and the point lies beyond the first digit, one more digit suffices. The scaled interval is wider than a tenth, and its endpoints cannot be decimal grid points. Round the residue to tenths. The only binary fractions exactly halfway between tenths are 0.25 and 0.75, which round to 0.2 and 0.8. For other exponents the general path tests a coarse and a finer grid, including the uniform spacing of subnormals.
4. Expand 16 digits with independent quotients by 10⁴, 10⁸ and 10¹². Apple Clang on ARM64 loads three verified reciprocals with `ldp` and `ldr`. NEON, SSSE3 and Wasm SIMD insert the point and select the prefix stores with byte shuffles. Each 16-byte shuffle mask fits in a 32-byte aligned row even after skipping two zeros. SWAR inserts the point in one 64-bit word for binary32 and two for binary64, keeping the last displaced digit when removing a leading zero.
5. Fixed notation wins a length tie. If an integer needs more digits than its round-trip significand, emit its exact units. In scientific notation the exponent occupies at least four bytes. The ordinary writer can start its final four-byte significand stores at the exponent position and replace the overlap with the exponent without touching the suffix.
6. Constant evaluation, short buffers, special values and unresolved rounding cases retain the exact interval calculation. It scales both binary boundaries, accounts for asymmetric intervals at powers of two and removes decimal places while an integer still fits.

The [generator](../../tools/format_powers.py) verifies both coarse endpoints for every regular binary significand at every exponent. For each parity it splits the exact and approximate affine functions at their crossing. Their floors are ordered within each piece, so equality of integer floor sums proves pointwise equality. The same check covers reciprocal divisions for all integers below 10¹⁶. Before alignment the general factors and exponent text take 39,832 bytes. The four-digit lookup takes 40,000 bytes, the fixed scales take 1,424 bytes, vector masks take 672 bytes and Apple’s reciprocals take 24 bytes.

The [long test](../../tests/format_exhaustive.cpp) compares both output APIs with `std::to_chars` on all 4,278,190,080 finite binary32 encodings and 100,000,000 binary64 samples. The latter cover hundredths and adjacent values, random finite bit patterns and large integers. It also checks every byte following the ordinary result and the byte beyond the overwrite buffer.

```sh
python3 tools/format_powers.py
clang++ -std=c++20 -O3 -Iinclude tests/format.cpp -o build/check-format
build/check-format
clang++ -std=c++20 -O3 -pthread -Iinclude tests/format_exhaustive.cpp -o build/check-all
build/check-all
clang++ -std=c++20 -O3 -pthread -Iinclude -DFFF_SWAR tests/format_exhaustive.cpp -o build/check-swar
build/check-swar
```

## Earlier standard library comparison

The [standard library driver](../../bench/format.cpp) uses 32-byte slots and checks each output length and its published bytes after every batch. It covers signed 1–19 digit integers and finite random floats and doubles. This separate run has 9,000 pairs per row.

| Host | Type | std ns | fff ns | Ratio |
|---|---|---:|---:|---:|
| [M3 Max](arm64-std.csv.gz) | int64 | 13.583 | 10.167 | 1.336× |
| M3 Max | float | 26.834 | 7.041 | 3.827× |
| M3 Max | double | 30.458 | 5.917 | 5.170× |
| [i9-9880H](x86_64-std.csv.gz) | int64 | 18.988 | 14.291 | 1.329× |
| i9-9880H | float | 42.181 | 13.219 | 3.190× |
| i9-9880H | double | 44.361 | 14.941 | 2.969× |

```sh
clang++ -std=c++20 -O3 "$ARCH" -Iinclude bench/format.cpp -o build/write
${AFFINITY:-} build/write > build/write.csv
```

The initial [ARM64](arm64.csv.gz) and [x86-64](x86_64.csv.gz) standard library runs predate the block writer and used the original length checksum loop.
