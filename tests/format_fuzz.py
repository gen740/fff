"""Check the formatting benchmark against the CLI and parsed source batches."""
import ast
import csv
import gzip
import re
import subprocess
from pathlib import Path
from statistics import median

folder = Path("docs/benchmarks")
html = (folder / "format.html").read_text()
ids = re.findall(r' id="([^"]+)"', html)
assert len(ids) == len(set(ids))
assert set(re.findall(r'href="#([^"]+)"', html)) <= set(ids)
panels = dict(re.findall(r'<div class="selection" id="([^"]+)">(.*?)'
                         r'<h2 class="matrix-title"', html, re.S))
with (folder / "format.csv").open() as src:
    rows = list(csv.DictReader(src))
assert len(rows) == 96 and len(panels) == 192


def check_panel(row, prefix, numerator, denominator, ratio):
    key = "-".join(row[k] for k in ("target", "type", "profile", "aggregation"))
    panel = panels.pop(prefix + key)
    speedup = float(row[ratio])
    assert f'<strong>{speedup:.3f}×</strong>' in panel
    for name in (numerator, denominator):
        assert f'<b>{float(row[name + "_p50_ns"]):.3f} ns</b>' in panel
    assert f'{int(row["written"]):,} values written' in panel
    assert f'{int(row["partial"]):,} successful prefixes' in panel
    choices = dict(re.findall(r'<nav class="choices" aria-label="([^"]+)">(.*?)</nav>', panel))
    assert re.findall(r'href="#([^"]+)"', choices["Compare"]) == [key, "overwrite-" + key, "gain-" + key]
    assert f'href="#{prefix}{key}" aria-current="page"' in choices["Compare"]
    assert choices["Type"].count("<a ") == 6 and choices["Target"].count("<a ") == 4
    assert ("Inputs" in choices) == (row["type"] in ("float", "double"))
    assert all(group.count('aria-current="page"') == 1 for group in choices.values())
    time = re.search(r'<svg [^>]*aria-label="Mean time[^>]*>(.*?)</svg>', panel, re.S)[1]
    left = re.search(r'class="rule" d="M([\d.]+) ', time)[1]
    zero = re.search(r'<text x="([\d.]+)" [^>]*>0</text>', time)[1]
    assert float(left) == float(zero)
    ticks = [float(v) for v in re.findall(r'>([\d.]+)×</text>', panel)]
    assert min(ticks) <= 1 <= max(ticks) and min(ticks) <= speedup <= max(ticks)


for row in rows:
    if not row["target"].endswith("-one"):
        check_panel(row, "", "reference", "fff", "ratio_p50")
overwrite = Path("results/format/overwrite")
assert (folder / "overwrite.csv").read_bytes() == (overwrite / "summary.csv").read_bytes()
with (folder / "overwrite.csv").open() as src:
    summary = list(csv.DictReader(src))
for row in summary:
    if row["seed"] == "740":
        check_panel(row, "overwrite-", "reference", "overwrite", "reference_over_overwrite_p50")
        check_panel(row, "gain-", "fff", "overwrite", "fff_over_overwrite_p50")
assert not panels

with gzip.open("results/format/fuzz/arm64.csv.gz", "rt") as source:
    raw = list(csv.DictReader(source))
for row in rows:
    if row["target"] != "arm64" or row["aggregation"] != "pairs":
        continue
    typ, profile = row["type"], row["profile"]
    records = [r for r in raw if r["type"] == typ and r["profile"] == profile]
    assert len(records) == 9000
    ns = [int(r["fff_ns"]) / int(r["written"]) for r in records]
    assert round(median(ns), 6) == float(row["fff_p50_ns"])
    # A shuffled batch ID always refers to the original 1,000 inputs.
    sample = records[0]
    args = ["./fuzz", "--to-chars", "--type", typ, "--seed", row["seed"],
            "--skip", str(int(sample["batch"]) * 1000), "--count", "1000"]
    if profile == "short":
        args.extend(["--hint", "short_numbers"])
    lines = subprocess.check_output(args).decode("ascii").splitlines()
    assert len(lines) == 1000
    for status in ("partial", "range", "invalid"):
        assert sum(s.startswith(status) for s in lines) == int(sample[status])
    values = [ast.literal_eval(s.split("  output ")[1]) for s in lines if "  output " in s]
    assert len(values) == int(sample["written"])
    assert sum(map(len, values)) == int(sample["fff_bytes"])
print("Verified 192 formatting views, per-success times and 8 CLI batch replays")

# The optional third writer must preserve the original inputs and order.
for path in sorted(overwrite.glob("*.csv.gz")):
    target = path.name.split(".")[0]
    runs = {}
    with gzip.open(path, "rt") as new, gzip.open(overwrite.parent / "fuzz" / path.name, "rt") as original:
        for row, pair in zip(csv.DictReader(new), csv.DictReader(original), strict=True):
            assert all(row[k] == v for k, v in pair.items() if not k.endswith("_ns"))
            assert row["overwrite_position"] in ("0", "1", "2")
            n, t = int(row["written"]), int(row["overwrite_ns"])
            assert t > 0
            key = row["type"], row["profile"]
            runs.setdefault(key, []).append((t / n, int(row["fff_ns"]) / t, int(row["reference_ns"]) / t))
    assert len(runs) == 8
    for row in summary:
        if row["target"] != target or row["seed"] != "740" or row["aggregation"] != "pairs":
            continue
        series = runs.pop((row["type"], row["profile"]))
        assert len(series) == 9000
        for name, samples in zip(("overwrite_p50_ns", "fff_over_overwrite_p50",
                                  "reference_over_overwrite_p50"), zip(*series)):
            assert round(median(samples), 6) == float(row[name])
    assert not runs
print("Verified overwrite timings and replay order against the two-writer runs")
