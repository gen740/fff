"""Check the generated offline benchmark page against its summary CSV."""

import csv
import re
from itertools import product
from pathlib import Path

root = Path(__file__).resolve().parents[1] / "docs" / "benchmarks"
html = (root / "index.html").read_text()
with (root / "histograms.csv").open() as f:
    rows = list(csv.DictReader(f))

targets = ("arm64", "x86_64", "wasmtime-simd", "wasmtime-swar")
floats = ("float", "double")
integers = ("int32", "uint32", "int64", "uint64")
apis = ("from_chars", "advanced")
modes = ("pairs", "batches")
expected = set(product(targets, floats, apis, range(8), modes))
expected.update(product(targets, integers, apis, [0], modes))
ids = re.findall(r' id="([^"]+)"', html)
assert len(ids) == len(set(ids))
assert set(re.findall(r'href="#([^"]+)"', html)) <= set(ids)

panels = dict(re.findall(r'<div class="selection" id="([^"]+)">(.*?)'
                         r'<h2 class="matrix-title"', html, re.S))
assert len(panels) == len(rows) == len(expected)
for row in rows:
    target, typ, api, mode = (row[k] for k in ("target", "type", "api", "aggregation"))
    h = int(row["hints"])
    expected.remove((target, typ, api, h, mode))
    key = (f"{api}-{mode}" if (target, typ, h) == ("arm64", "float", 0)
           else f"{target}-{typ}-{api}-{h}-{mode}")
    panel = panels.pop(key)
    assert f'<strong>{float(row["ratio_p50"]):.3f}×</strong>' in panel
    choices = dict(re.findall(r'<nav class="choices" aria-label="([^"]+)">(.*?)</nav>', panel))
    assert ("Hints" in choices) == (typ in floats)
    assert set(re.findall(r'>(\w+)</a>', choices["Type"])) == set(floats + integers)
    assert choices["Target"].count("<a ") == len(targets)
    assert all(group.count('aria-current="page"') == 1 for group in choices.values())

    # Check the plotted origin, including the charts inside hint comparisons.
    times = re.findall(r'<svg [^>]*aria-label="Mean time[^>]*>(.*?)</svg>', panel, re.S)
    assert len(times) == panel.count('class="parity"') == (3 if h else 1)
    for svg in times:
        left = re.search(r'class="rule" d="M([\d.]+) ', svg)[1]
        zero = re.search(r'<text x="([\d.]+)" [^>]*>0</text>', svg)[1]
        assert float(left) == float(zero), key
        assert svg.count('class="median ') == 2

print(f"Verified {len(rows)} benchmark views, links, selectors and time axes")
