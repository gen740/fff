"""Summarize paired 1000-input batches from hint_matrix.cpp."""
import csv
import gzip
import shutil
import sys
from collections import defaultdict
from pathlib import Path
from statistics import median, quantiles

flags = ("unpredictable_sign", "assume_round_to_nearest", "short_numbers")


def report(timings, counts, output):
    output.mkdir(parents=True, exist_ok=True)
    rows = defaultdict(list)
    with timings.open() as f:
        reader = csv.reader(f)
        next(reader)
        for typ, api, profile, bits, rnd, batch, *values in reader:
            key = typ, api, profile, int(bits)
            rows[key].append((1000 * int(rnd) + int(batch), *map(int, values)))
    with counts.open() as f:
        inputs = list(csv.DictReader(f))
    apis = ("from_chars", "advanced")
    floats = {(t, a, "short" if h & 4 else "mixed", h)
              for t in ("float", "double") for a in apis for h in range(8)}
    integers = {(t, a, "decimal", 0)
                for t in ("int32", "uint32", "int64", "uint64") for a in apis}
    if rows.keys() not in (floats, integers) or len(inputs) != len(rows):
        raise ValueError("expected a complete floating-point or decimal integer matrix")
    with (output / "summary.csv").open("w", newline="") as f:
        writer = csv.writer(f, lineterminator="\n")
        names = ("ff_control", "fff_control", "fast_float", "fff")
        writer.writerow(
            ["type", "api", "profile", "bits", "hints"]
            + [name + "_p50_ns" for name in names]
            + [name + "_p95_ns" for name in names]
            + ["fff_vs_fast_float", "fff_gain", "fast_float_gain", "fff_wins_pct"]
        )
        for row in inputs:
            h = int(row["hints"])
            key = row["type"], row["api"], row["profile"], h
            n = int(row["count"])
            if n != 1000000 or int(row["range"]) * 10 > n:
                raise ValueError(key)
            if h & 4 and int(row["short_ok"]) * 10 < n * 9:
                raise ValueError(key)
            samples = rows.pop(key)
            if sorted(s[0] for s in samples) != list(range(9000)):
                raise ValueError(key)
            _, *series = zip(*samples)
            p50 = [median(v) / 1000 for v in series]
            p95 = [quantiles(v, n=100)[94] / 1000 for v in series]
            ratios = [median(s[i] / s[j] for s in samples) for i, j in ((3, 4), (2, 4), (1, 3))]
            wins = 100 * sum(s[4] < s[3] for s in samples) / len(samples)
            hint = "|".join(v for i, v in enumerate(flags) if h & (1 << i)) or "none"
            writer.writerow([*key, hint, *(round(x, 4) for x in p50 + p95 + ratios + [wins])])
    shutil.copyfile(counts, output / "cases.csv")
    with timings.open("rb") as src, gzip.open(output / "times.csv.gz", "wb", compresslevel=5) as dst:
        shutil.copyfileobj(src, dst)


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: hint_report.py TIMES.csv CASES.csv OUTPUT_DIR")
    report(*map(Path, sys.argv[1:]))
