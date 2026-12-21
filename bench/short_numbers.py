"""Collect the paired timings from repeated short_numbers.cpp runs."""

import csv
import gzip
import sys
from collections import defaultdict
from pathlib import Path
from statistics import median, quantiles

if len(sys.argv) < 3:
    sys.exit("usage: python3 bench/short_numbers.py OUTPUT_DIR RUN.csv [RUN.csv ...]")

out = Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)
names = ["fast_float", "fast_float_short", "fff", "fff_short"]
columns = ["type", "case", "round", "batch"] + [x + "_ns" for x in names]
samples = defaultdict(list)
with gzip.open(out / "times.csv.gz", "wt", newline="") as f:
    writer = csv.writer(f)
    writer.writerow(["run", *columns])
    for run, path in enumerate(sys.argv[2:], 1):
        with open(path, newline="") as source:
            reader = csv.reader(source)
            assert next(reader) == columns
            seen = set()
            for row in reader:
                key = tuple(row[:4])
                assert key not in seen
                seen.add(key)
                times = tuple(map(float, row[4:]))
                assert len(times) == 4 and min(times) > 0
                samples[key[:2]].append(times)
                writer.writerow([run, *row])
            assert len(seen) == 2 * 10 * 15 * 16

with (out / "summary.csv").open("w", newline="") as f:
    writer = csv.writer(f)
    writer.writerow(
        ["type", "case", "samples"]
        + [x + "_p50_ns" for x in names]
        + [x + "_p95_ns" for x in names]
        + ["fff_short_vs_fff", "fff_short_vs_fast_float_short"]
    )
    for key, rows in samples.items():
        assert len(rows) == (len(sys.argv) - 2) * 15 * 16
        p50 = [median(x) for x in zip(*rows)]
        p95 = [quantiles(x, n=100)[94] for x in zip(*rows)]
        ratios = [median(r[i] / r[3] for r in rows) for i in (2, 1)]
        writer.writerow([*key, len(rows), *(round(x, 4) for x in p50 + p95 + ratios)])
