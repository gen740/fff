"""Summarize the C++ pairs saved by integers.sh, including optional Wasm runs."""

import csv
import gzip
from collections import defaultdict
from pathlib import Path
from statistics import quantiles
import sys

root = Path(sys.argv[1])
with (root / "cpp-summary.csv").open("w", newline="") as dst:
    writer = csv.writer(dst)
    writer.writerow(
        ["build", "case", "mode", "pairs"]
        + [
            f"{name}_{q}"
            for name in ("fast_float_ns", "fff_ns", "speedup")
            for q in ("q1", "median", "q3")
        ]
    )
    for path in sorted(root.glob("*/cpp.csv.gz")):
        samples = defaultdict(list)
        with gzip.open(path, "rt") as src:
            for row in csv.DictReader(src):
                x, y = float(row["fast_float"]), float(row["fff"])
                samples[row["case"], row["mode"]].append((x, y, x / y))
        for key, pairs in samples.items():
            writer.writerow(
                [path.parent.name, *key, len(pairs)]
                + [
                    round(v, 5)
                    for series in zip(*pairs)
                    for v in quantiles(series, method="inclusive")
                ]
            )
