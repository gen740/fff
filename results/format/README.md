# Writing numbers with to_chars

## Values from the parsing benchmark

The [primary benchmark](../../bench/format_fuzz.cpp) replays the same one million generated strings per input profile as the parsing measurements, with seed 740. The writer gets the exact typed result of each successful `fff::from_chars` call, in order, including repeated values, signed zero and successful prefixes. Both writers receive the same values. Only the output loops are timed.

Each row shows the median of 9,000 paired ratios of reference time to fff time. **Above 1× favors fff.** Open the [offline histograms](../../docs/benchmarks/format.html) for absolute times, p95s and batch medians. The [summary CSV](../../docs/benchmarks/format.csv) includes separate single-translation-unit controls for both native hosts.

| Input | Values written | Includes prefixes | Reference | M3 Max | i9-9880H | Wasmtime SIMD | Wasmtime SWAR |
|---|---:|---:|---|---:|---:|---:|---:|
| float | 950,048 | 104,145 | Żmij 1.2 | 0.694× | 0.735× | 1.048× | 1.043× |
| double | 949,873 | 133,501 | Żmij 1.2 | 0.611× | 0.815× | 1.109× | 1.102× |
| int32 | 950,326 | 134,702 | std::to_chars | 2.511× | 2.058× | 1.918× | 1.908× |
| uint32 | 949,860 | 152,463 | std::to_chars | 2.115× | 1.843× | 1.645× | 1.619× |
| int64 | 950,215 | 157,226 | std::to_chars | 2.738× | 2.155× | 2.058× | 2.037× |
| uint64 | 949,943 | 170,721 | std::to_chars | 2.516× | 1.886× | 1.877× | 1.885× |
| float short | 1,000,000 | 25,115 | Żmij 1.2 | 1.044× | 1.167× | 1.332× | 1.322× |
| double short | 1,000,000 | 25,115 | Żmij 1.2 | 1.065× | 1.760× | 1.665× | 1.712× |

The median favors fff in 28 of 32 comparisons. Mixed floats and doubles on both native CPUs remain slower than Żmij. A [second seed](fuzz/seed42.csv) gives the same winner in each cell. These counts use the four main builds and exclude single-translation-unit controls.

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
| float mixed | 1.171× | 1.194× | 1.154× | 1.133× |
| double mixed | 1.292× | 1.234× | 1.157× | 1.166× |
| int32 | 1.426× | 1.504× | 1.284× | 1.281× |
| uint32 | 1.440× | 1.546× | 1.267× | 1.274× |
| int64 | 1.196× | 1.170× | 1.159× | 1.165× |
| uint64 | 1.146× | 1.124× | 1.155× | 1.135× |
| float short | 1.272× | 1.292× | 1.188× | 1.179× |
| double short | 1.346× | 1.322× | 1.198× | 1.206× |

On both seeds overwrite won all 32 comparisons against ordinary fff and 29 against the reference. Żmij remained faster on mixed floats on both native hosts and mixed doubles on the M3 Max. The mixed double lead on Intel was small at 1.030× and 1.029×. These timings measure independent output slots. Appending fields to a shared buffer can change the cost of overlapping stores.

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

The [C and C++ core](../../include/fff/format.h) uses block stores on little-endian systems when the caller provides 19 bytes for binary32 or 27 bytes for binary64. Smaller buffers work when the result fits. Ordinary `to_chars` changes only the bytes in `[first, result.ptr)`. The overwrite variant shares its rounding and notation logic and may use the rest of the range for packed digits and the exponent. A failed write leaves the whole buffer intact in both modes.

Decimal integers split into blocks of eight digits. Two lookups of four digits each produce a block. The prefix length determines which one-, two- and four-byte stores fit. Stores that would cross the end of the result go to a local variable. Full blocks cover any overlap. The Intel implementation uses conditional moves to select addresses. This avoids unpredictable branches in the measured Clang build.

1. For a binary value `m × 2^e` in the common range, choose a decimal scale `10^k` from the binary exponent, with k from 2 through 6. The multiplier `T = 2^(64+e) × 10^k` is an exact integer smaller than 2^64. The product `m × T` gives the decimal integer in its high word and the residue in its low word. Adding half of T to the residue tests whether a decimal lies inside the rounding interval. A carry rounds up. If the test succeeds and the result fits seven digits, the writer inserts the decimal point and trims fractional zeros.
2. For a regular normal value, choose a coarse decimal step just wider than the binary rounding interval. A single scaled product and an unsigned carry test identify whether an integer fits, accounting for ties to even. If none fits, the next finer step suffices. Values too close to a rounding midpoint use the exact interval path.
3. Count trailing zeros in packed digit bytes. NEON and SSSE3 insert the point with a byte shuffle. The scalar path selects the shifted bytes using two masks. Fixed notation wins ties in total length. When the integer has more digits than the round-trip significand, the writer fills in the exact units.
4. Constant evaluation, short buffers, special values and ambiguous cases use the original interval calculation. It scales both binary boundaries, accounts for the asymmetric interval at powers of two and removes decimal places while an integer still fits.

The [generator](../../tools/format_powers.py) verifies both coarse endpoints for every regular binary significand at every exponent. For each parity it splits the exact and approximate affine functions at their crossing. Their floors are ordered within each piece, so equality of integer floor sums proves pointwise equality. It also verifies the reciprocal divisions used to pack digits. The general path uses 39,832 bytes of factors and exponent text before alignment. The four-digit lookup adds 40,000 bytes and the short decimal scales add 768 bytes. The generator checks the scale bounds and asymmetric intervals at powers of two.

```sh
python3 tools/format_powers.py
clang++ -std=c++20 -O3 -Iinclude tests/format.cpp -o build/check-format
build/check-format
clang++ -std=c++20 -O3 -pthread -Iinclude tests/format_exhaustive.cpp -o build/check-all
build/check-all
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
