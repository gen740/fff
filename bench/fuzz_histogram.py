"""Render the seed-740 batch distributions from the paired C++ timings."""

import csv
import gzip
import sys
from collections import defaultdict
from math import ceil
from pathlib import Path
from statistics import median, quantiles

root = Path(sys.argv[1]) if len(sys.argv) == 2 else Path("results/fuzz")
names = {
    "double": "double",
    "float": "float",
    "int64": "int64 · decimal",
    "uint64_hex": "uint64 · hexadecimal",
    "json": "double · JSON",
    "fixed": "double · fixed",
    "scientific": "double · scientific",
    "fortran": "double · Fortran",
}
data = defaultdict(lambda: defaultdict(dict))
with gzip.open(root / "times.csv.gz", "rt") as f:
    reader = csv.reader(f)
    next(reader)
    for name, r, b, order, x, y in reader:
        batch = data[name][int(b)]
        assert r not in batch and int(x) > 0 and int(y) > 0
        batch[r] = (int(x) / 125, int(y) / 125)

integers = "uint32" in data
if integers:
    names = {t: f"{t} · decimal" for t in ("int64", "uint64", "int32", "uint32")}

stats = {}
with (root / "summary.csv").open("w", newline="") as f:
    out = csv.writer(f)
    out.writerow(
        [
            "case",
            "batches",
            "inputs_per_batch",
            "rounds",
            "ff_p50",
            "fff_p50",
            "ff_p95",
            "fff_p95",
            "ff_max",
            "fff_max",
            "paired_speedup",
            "fff_faster_pct",
        ]
    )
    for name in names:
        rows = data.pop(name)
        assert len(rows) == 8000 and all(len(v) == 9 for v in rows.values())
        a, b = zip(
            *[
                (median(x), median(y))
                for x, y in (zip(*sample.values()) for sample in rows.values())
            ]
        )
        speed = median(x / y for x, y in zip(a, b))
        wins = sum(y < x for x, y in zip(a, b)) * 100 / len(a)
        p95 = lambda x: quantiles(x, n=100, method="inclusive")[94]
        stats[name] = (a, b, speed)
        out.writerow(
            [
                name,
                len(a),
                125,
                9,
                *[
                    round(x, 5)
                    for x in (
                        median(a),
                        median(b),
                        p95(a),
                        p95(b),
                        max(a),
                        max(b),
                        speed,
                        wins,
                    )
                ],
            ]
        )
assert not data

navy = "#172e49"
blue = "#1264a4"
orange = "#c4520a"
slate = "#495f73"


def label(x, y, text, size=15, color=navy, bold=False, anchor="start"):
    return f'<text x="{x}" y="{y}" font-size="{size}" fill="{color}" font-weight="{700 if bold else 400}" text-anchor="{anchor}">{text}</text>'


def panel(name, y):
    a, b, speed = stats[name]
    small = integers or name in ("int64", "uint64_hex")
    # Round to the nearest ns (one third ns for integer workloads).
    step = 1 / 3 if small else 1
    lo, hi = (4, 24) if integers else ((7, 23) if small else (15, 55))
    lo = min(lo, int(min(min(a), min(b))))
    bins = round((hi - lo) / step) + 1

    def hist(xs):
        counts = [0] * bins
        for v in xs:
            idx = round((v - lo) / step)
            assert idx >= 0
            counts[min(idx, bins - 1)] += 1
        assert sum(counts) == 8000
        return [n / 80 for n in counts]

    ha, hb = hist(a), hist(b)
    unit = max(1, ceil(max(ha + hb) / 4))
    left, bottom = 98, 282
    dx = 922 / bins
    x = lambda i: left + dx * i
    pos = lambda v: bottom - 45 * v / unit
    g = [
        f'<g transform="translate(0 {y})">',
        '<rect x="30" y="0" width="1020" height="345" rx="14" fill="#fff"/>',
        label(57, 39, names[name], 25, navy, True),
        label(1018, 39, f"{speed:.2f}×  fast_float / fff", 19, navy, True, "end"),
    ]
    for i, (values, title, color, fill) in enumerate(
        [(a, "fast_float 9.0.1", blue, "#a5d1ee"), (b, "fff", orange, "url(#hatch)")]
    ):
        xx = 58 + 308 * i
        g += [
            f'<rect x="{xx}" y="61" width="21" height="14" fill="{fill}" stroke="{color}"/>',
            label(xx + 30, 74, f"{title}    {median(values):.2f} ns", 17, color, True),
        ]
    g.append(label(1018, 74, "Median batch time per input", 15, slate, False, "end"))
    for i in range(5):
        yy = pos(i * unit)
        g += [
            label(left - 12, yy + 5, f"{i * unit}%", 14, slate, False, "end"),
            f'<path d="M{left} {yy}H1020" stroke="#d6e1ea"/>',
        ]
    for h, col, fill in [(ha, blue, "#a5d1ee"), (hb, orange, "url(#hatch)")]:
        for i, v in enumerate(h):
            if v:
                height = max(1, bottom - pos(v))
                g.append(
                    f'<rect x="{x(i) + 0.6}" y="{bottom - height}" width="{dx - 1.2}" height="{height}" stroke="{col}" fill="{fill}"><title>{v:.4g}%</title></rect>'
                )
    for i in range(0, bins - 2, 6 if small else 5):
        g.append(
            label(x(i + 0.5), 305, f"{lo + i * step:g}", 14, slate, False, "middle")
        )
    g.append(label(1020, 305, f"≥{hi}" if small else "≥55", 14, slate, False, "end"))
    # Label the final overflow bin with its lowest rounded value.
    g.append(
        label(
            558,
            330,
            "Batch mean  ·  ns per input  ·  faster to the left",
            15,
            slate,
            False,
            "middle",
        )
    )
    return "".join(g) + "</g>"


def render(filename, cases):
    height = 156 + 364 * len(cases) + 44
    body = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="1080" height="{height}" viewBox="0 0 1080 {height}" font-family="Helvetica Neue, Helvetica, Arial, sans-serif">',
        '<defs><pattern id="hatch" width="7" height="7" patternUnits="userSpaceOnUse"><rect width="7" height="7" fill="#ffcb95" fill-opacity=".55"/><path d="M-1 1L1 -1M0 7L7 0M6 8L8 6" stroke="#d96b1a" stroke-width="1.6"/></pattern></defs>',
        '<rect width="100%" height="100%" fill="#eff4f8"/>',
        label(40, 49, "Fuzz inputs   /   fast_float vs fff", 32, navy, True),
        label(
            40,
            85,
            "Apple M3 Max    ·    Apple Clang 21    ·    C++20  -O3  -mcpu=native    ·    Seed 740",
            17,
            slate,
        ),
        label(
            40,
            119,
            "1,000,000 inputs    /    8,000 batches of 125    /    Median of 9 rounds per batch",
            18,
            navy,
            True,
        ),
    ]
    body.extend(panel(n, 154 + 364 * i) for i, n in enumerate(cases))
    body.append(
        label(
            40,
            height - 23,
            "Y: share of batches     •     X: rounded batch means     •     Speedup: median paired ratio     •     Invalid inputs included",
            15,
            slate,
        )
    )
    (root / (filename + ".svg")).write_text("".join(body) + "</svg>\n")


if integers:
    render("integer", names)
else:
    render("floating", ["double", "float"])
    render("integer", ["int64", "uint64_hex"])
    render("formats", ["json", "fixed", "scientific", "fortran"])
