"""Summarize batch pairs separately for every layout and input seed."""
import csv
import gzip
import sys
from collections import defaultdict
from math import sqrt
from pathlib import Path
from statistics import median, quantiles


def order_effects(pairs):
    # A warm second read can split the raw ratios into two modes. Match
    # the same batch across reversed passes before taking the median.
    visits = {}
    by_first = ([], [])
    for _, _, ratio, batch, turn, first in pairs:
        key = batch, turn // 2
        cycle = visits.setdefault(key, [None, None])
        if first not in (0, 1) or cycle[turn % 2] is not None:
            raise ValueError(f"invalid visit to batch {batch} in pass {turn}")
        cycle[turn % 2] = (first, ratio)
        by_first[first].append(ratio)
    if any(a is None or b is None or a[0] == b[0] for a, b in visits.values()):
        raise ValueError("each batch must reverse reader order on the next pass")
    balanced = [sqrt(a[1] * b[1]) for a, b in visits.values()]
    return (*by_first, balanced)


writer = csv.writer(sys.stdout, lineterminator="\n")
writer.writerow(["run", "comparison", "order", "seed", "type", "profile", "pairs",
                 "before_ns", "after_ns", "before_p95_ns", "after_p95_ns", "delta_pct",
                 "before_first_pct", "after_first_pct", "balanced_pct"])
for path in map(Path, sys.argv[1:]):
    variant, order, seed = path.name.split(".")[0].rsplit("-", 2)
    groups = defaultdict(list)
    with gzip.open(path, "rt") as stream:
        for row in csv.DictReader(stream):
            before, after, count = (int(row[k]) for k in ("before", "after", "count"))
            if row["seed"] != seed or min(before, after, count) <= 0:
                raise ValueError(f"invalid measurement in {path}")
            groups[row["type"], row["profile"]].append(
                (before / count, after / count, after / before,
                 int(row["batch"]), int(row["round"]), int(row["first"])))
    for case, pairs in groups.items():
        a, b, ratios, *_ = zip(*pairs)
        p95 = [quantiles(times, n=100, method="inclusive")[94] for times in (a, b)]
        writer.writerow([path.parent.name, variant, order, seed, *case, len(pairs),
                         *[round(v, 4) for v in (median(a), median(b), *p95)],
                         *[round((median(xs) - 1) * 100, 3)
                           for xs in (ratios, *order_effects(pairs))]])
