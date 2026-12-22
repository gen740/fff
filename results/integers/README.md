# Decimal integer parsing

These results use the original fixed comma suffix. Current timing runs use [type-specific inputs](../../bench/fuzz_corpus.h) with a 10% ceiling on range errors. Set `CXXFLAGS=-DFFF_FUZZ_LEGACY` to reproduce the archived input sequence.

Apple M3 Max, Apple Clang 21, -O3 -mcpu=native. [Fuzz histograms](integer.svg) · [Fuzz medians and wins](summary.csv) · [Outcomes](cases.csv) · [Final input lengths](lengths.csv) · [C++ paired medians and quartiles](cpp-summary.csv)

## Which inputs reach the parser?

The [generator](../../tests/fuzz_inputs.h) draws the sign and the number of digits independently. Half the time it draws the count from 0–15 and half from 0–63. Each digit is sampled independently, including leading zeros. Each length from 0 to 15 has five times the probability of each length from 16 to 63 before punctuation and mutations. The expected share below 16 digits is 62.5%.

The archived generator may insert a point anywhere (1/2), append a signed exponent of magnitude 0–399 (1/5), and adds a point with 2,048 nines every thousandth case starting at zero. It then independently attempts to append a comma and 20 digits (1/2), replace a byte if nonempty (1/3), and truncate at a random boundary (1/4). Even an empty input can result. All types see the same bytes.

Seed 740, one million generated spans. The final length includes any sign, punctuation, suffix and damaged bytes. There were 23,513 one-byte inputs including 8,061 single digits. Exactly 834 were "3" and 784 were "4". Many more spans begin with one digit followed by a delimiter. Use the following commands from the project root.

```sh
CXXFLAGS=-DFFF_FUZZ_LEGACY ./fuzz --type int64 --seed 740 --count 12 --stages
CXXFLAGS=-DFFF_FUZZ_LEGACY ./fuzz --type int64 --seed 740 --count 1000000 --length 1 --filter whole | sort | uniq -c
```

The [raw fuzz timings](times.csv.gz) use the same 8,000 batches of 125 spans for every type. Each histogram point summarizes nine timings of one batch after warmup. Each median speedup pairs fast_float 9.0.1 and fff on the same batch. The four cases here use decimal syntax, including uint64. The [earlier study](../fuzz/README.md) used hexadecimal for uint64.

## C11 kernel comparison

Streamed int64, median ns per input. Paired speedups in the [raw and summary tables](int) use the same batch, round and mode. Each batch has 4,096 inputs. The driver shuffles the C objects for every batch. The reference and checksum checks run outside the timer. There are 16 batches, one warmup and 15 measured rounds. Single uses the exact token end. Stream supplies the rest of the comma-separated corpus.

| Input | Previous | New SWAR | Matched NEON | Selected | Previous / selected |
|---|---:|---:|---:|---:|---:|
| Small | 7.57 | 6.22 | 6.02 | 6.00 | 1.26 |
| Wide | 9.18 | 6.21 | 8.20 | 8.11 | 1.13 |
| Random 64-bit | 10.91 | 5.18 | 4.90 | 4.88 | 2.23 |
| Mixed | 9.44 | 6.91 | 7.19 | 7.20 | 1.31 |
| Overflow | 113.44 | 19.11 | 19.08 | 19.13 | 5.97 |

The [new scanner](../../include/fff/detail/parse/integer_prefix.h) includes the sign in the window so digit loads do not wait for a sign-dependent address. For signed 64-bit on Apple Silicon, the NEON mask locates the delimiter and clears a possible sign. A complete window uses independent SWAR halves, removing the variable alignment work. Shorter prefixes use a sliding shuffle and dot product. In the assembly variant BIC clears invalid lanes while the mask moves to a general-purpose register. Across the ten signed 64-bit rows, the geometric mean of matched intrinsic time divided by hand ASM time was 1.003. This is close to parity. Individual rows favor either implementation. Most of the gain comes from the algorithm. The default favors random64 and fuzz throughput. The SWAR option is faster for wide inputs.

The default uses SWAR for [uint64](uint), [int32](int32) and [uint32](uint32). For 8–11 accessible bytes a validated final word can supply the remaining 0–3 digits without another variable-length scan. Once overflow is certain, the parser locates the first non-digit without further accumulation. Long leading zeros remain valid. The pure object also uses the portable digit skip loop. The swar object retains the Apple vector skip loop. The matched and hand objects force the integer NEON algorithm for all widths.

## C++ and Wasm

The C++ runs time the public APIs against fast_float 9.0.1. Small uses 1–9 digits, wide 10–18, mixed 1–18 (1–9 for 32-bit), overflow 96–191. Each range is uniformly sampled and starts with a nonzero digit. Random32 and random64 format random integer bit patterns. Signed cases include both signs. These workloads are separate from the mutation corpus. On native Apple Silicon, random uint64 single was a tie at 6.60 ns. The other native median paired ratios exceeded one.

The Wasmtime 50.0.0 runs use Emscripten 6.0.9, five measured rounds and 32 passes per timing. The SIMD128 and scalar builds use the new SWAR prefix. SIMD128 random64 stream fell from 13.73 to 6.96 ns, while single regressed from 5.76 to 7.77 ns. Both still trail fast_float on random64. Scalar Wasm random64 single fell from 12.59 to 8.08 ns. Emscripten reported Binaryen 133 where it expected 132. Both builds passed one million differential inputs. These runs measure Wasmtime on Apple Silicon only.

## Reproduction

```sh
CXXFLAGS=-DFFF_FUZZ_LEGACY sh bench/integers.sh
python3 bench/integer_report.py results/integers
python3 bench/fuzz_histogram.py results/integers
```

Set WASM=1 to include Wasmtime when em++ and wasmtime are available. For the archived comparisons PREVIOUS_INCLUDE pointed to a copy of the include directory saved before the changes. Without that variable the C previous row selects the old prefix with the current overflow scan, and Wasm skips the previous build. The [guard test](../../tests/integers.cpp) covers both ends of a readable page, all possible byte replacements through 24 digits, limits and long zero prefixes. The benchmark dependency stays outside the public headers.
