"""Summarize batch pairs separately for every layout and input seed."""
import csv
import gzip
import sys
from collections import defaultdict
from pathlib import Path
from statistics import median, quantiles

writer = csv.writer(sys.stdout, lineterminator="\n")
writer.writerow(["run", "comparison", "order", "seed", "type", "profile", "pairs",
                 "before_ns", "after_ns", "before_p95_ns", "after_p95_ns", "delta_pct"])
for path in map(Path, sys.argv[1:]):
    variant, order, seed = path.name.split(".")[0].rsplit("-", 2)
    groups = defaultdict(list)
    with gzip.open(path, "rt") as stream:
        for row in csv.DictReader(stream):
            before, after, count = (int(row[k]) for k in ("before", "after", "count"))
            if row["seed"] != seed or min(before, after, count) <= 0:
                raise ValueError(f"invalid measurement in {path}")
            groups[row["type"], row["profile"]].append(
                (before / count, after / count, after / before))
    for case, pairs in groups.items():
        a, b, ratios = zip(*pairs)
        p95 = [quantiles(times, n=100, method="inclusive")[94] for times in (a, b)]
        writer.writerow([path.parent.name, variant, order, seed, *case, len(pairs),
                         *[round(v, 4) for v in (median(a), median(b), *p95)],
                         round((median(ratios) - 1) * 100, 3)])
