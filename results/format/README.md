# Writing numbers with to_chars

The [driver](../../bench/format.cpp) compares the default C++ writer with the host standard library on one million values per type. It checks the output bytes and the length checksum after every batch. Each run uses 1,000 values, a fresh 32-byte slot per value, random writer order, one warmup pass and nine measured passes. Times are medians in ns per value. Ratios are medians of the 9,000 paired standard-library times divided by fff times.

| Host | Type | std | fff | Ratio |
|---|---|---:|---:|---:|
| [M3 Max](arm64.csv.gz) | int64 | 12.459 | 9.500 | 1.319× |
| M3 Max | float | 24.916 | 22.958 | 1.085× |
| M3 Max | double | 28.375 | 24.416 | 1.162× |
| [i9-9880H](x86_64.csv.gz) | int64 | 18.956 | 14.276 | 1.329× |
| i9-9880H | float | 42.440 | 37.280 | 1.139× |
| i9-9880H | double | 45.174 | 39.628 | 1.140× |

Seed 740 selects 1–19 digit signed integers and random finite binary32 and binary64 bit patterns. The integer corpus excludes zero and INT64_MIN, which have separate tests. The host libraries differ. Apple Clang used -mcpu=native. Linux Clang 21.1.8 used -march=native with CPU 2 affinity. Both used C++20 and -O3. Raw times are ns per batch.

## How the floating writer works

The [writer](../../include/fff/format.h) describes positive magnitudes as a significand times a power of two. It scales the two binary rounding boundaries to integers on a common decimal grid. An even significand owns its midpoint ties. The lower boundary at a power of two accounts for the narrower interval to its predecessor. The writer removes decimal places while the interval still contains an integer. It then selects the closest candidate with ties to even and uses the shorter of fixed or scientific notation. In fixed notation an exact integer can fill the same positions as the rounded digits followed by zeros.

The [table generator](../../tools/format_powers.py) checks the upper and strict lower estimates for all multipliers below 2⁵⁶ by summing floors with integer arithmetic. The estimates err in only one direction, so equality of the sums establishes equality at every point. The [differential tests](../../tests/format.cpp) also check every binary exponent, decimal boundaries, buffer lengths and random bit patterns.

```sh
python3 tools/format_powers.py
clang++ -std=c++20 -O3 -Iinclude tests/format.cpp -o build/check-format
build/check-format
clang++ -std=c++20 -O3 -march=native -Iinclude bench/format.cpp -o build/write
taskset -c 2 build/write > build/write.csv
```
