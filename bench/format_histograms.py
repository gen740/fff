"""Summarize paired to_chars runs and regenerate the offline formatting page."""
import csv
import gzip
import shutil
import sys
from collections import defaultdict
from itertools import product
from pathlib import Path
from statistics import median, quantiles

from hint_histograms import (BATCHES, CPUS, DOCS, FLOAT_TYPES, MODES, RATIO, ROUNDS,
                             TARGETS, TYPES, WIDTH, chart_pair, histogram, tabs, time_axis)

ROOT = DOCS.parent / "results"
INPUTS = [(t, "mixed" if t in FLOAT_TYPES else "decimal") for t in TYPES]
INPUTS.extend((t, "short") for t in FLOAT_TYPES)
COUNTS = ("written", "partial", "invalid", "range", "different", "reference_bytes", "fff_bytes")
# Some integer speedups exceed 4×. Keep the shared bin width and parity.
FORMAT_RATIO = (RATIO[0], 6000, *RATIO[2:])
VIEWS = ("write", "overwrite", "gain")


def reference(typ):
    return "Żmij" if typ in FLOAT_TYPES else "std::to_chars"


def writers(view, typ):
    return ("to_chars" if view == "gain" else reference(typ),
            "to_chars" if view == "write" else "to_chars_overwrite")


def measurements(path, overwrite=False):
    """Keep counts once per source batch, and check all repeats use the same values."""
    data = defaultdict(dict)
    metadata = defaultdict(dict)
    seeds = set()
    with gzip.open(path, "rt") as src:
        for row in csv.DictReader(src):
            seeds.add(int(row["seed"]))
            key = row["type"], row["profile"]
            b, r = int(row["batch"]), int(row["round"])
            counts = tuple(int(row[f]) for f in COUNTS)
            n, partial, invalid, errors, diff, ref_bytes, fff_bytes = counts
            a, f = int(row["reference_ns"]), int(row["fff_ns"])
            if (not 0 <= b < BATCHES or not 0 <= r < ROUNDS or (b, r) in data[key]
                    or metadata[key].setdefault(b, counts) != counts
                    or row["fff_first"] not in ("0", "1") or min(a, f, n) <= 0
                    or min(counts) < 0 or n + errors + invalid != WIDTH
                    or max(partial, diff) > n or min(ref_bytes, fff_bytes) < n):
                raise ValueError(f"Invalid measurement in {path} at {key} {b} {r}")
            times = (a, f)
            if overwrite:
                o = int(row["overwrite_ns"])
                if o <= 0 or row["overwrite_position"] not in ("0", "1", "2"):
                    raise ValueError(f"Invalid overwrite measurement in {path} at {key} {b} {r}")
                times += (o,)
            data[key][b, r] = times
    if len(seeds) != 1 or set(data) != set(INPUTS):
        raise ValueError(f"Unexpected input profiles in {path}")
    seed = seeds.pop()
    for key, samples in data.items():
        if len(samples) != BATCHES * ROUNDS:
            raise ValueError(f"Incomplete timing series in {path} for {key}")
        batches = [metadata[key][i] for i in range(BATCHES)]
        totals = dict(zip(COUNTS, map(sum, zip(*batches))))
        # Keep integer batch times for exact paired ratios and bin boundaries.
        runs = [samples[b, r] for b, r in product(range(BATCHES), range(ROUNDS))]
        medians = [tuple(map(median, zip(*runs[i:i + ROUNDS])))
                   for i in range(0, len(runs), ROUNDS)]
        widths = [c[0] for c in batches]
        run_sizes = [n for n in widths for _ in range(ROUNDS)]
        modes = (("pairs", runs, run_sizes), ("batches", medians, widths))
        yield key, seed, totals, batches, modes


def read(path, overwrite=False):
    for key, seed, totals, batches, modes in measurements(path, overwrite):
        # Use the same axis for all runs and the per-batch medians.
        _, runs, run_sizes = modes[0]
        axis = time_axis([[t * WIDTH // n for t, n in zip(col, run_sizes)]
                          for col in zip(*runs)])
        for mode, values, sizes in modes:
            # Always divide times from the same batch, pass and experiment.
            columns = list(zip(*values))
            times = [histogram(v, axis, sizes) for v in columns]
            for i, view in enumerate(("overwrite", "gain") if overwrite else ("write",)):
                a, b = columns[i], columns[-1]
                ratio = histogram(a, FORMAT_RATIO, b)
                ratio.update(wins=sum(x > y for x, y in zip(a, b)),
                             ties=sum(x == y for x, y in zip(a, b)))
                yield view, key, mode, dict(seed=seed, counts=totals, batches=batches,
                                            axis=axis, a=times[i], f=times[-1], ratio=ratio)


def overwrite_summary(paths, out):
    writer = csv.writer(out, lineterminator="\n")
    writer.writerow(["target", "seed", "type", "profile", "reference", "aggregation",
                     *COUNTS, "reference_p50_ns", "fff_p50_ns", "overwrite_p50_ns",
                     "reference_p95_ns", "fff_p95_ns", "overwrite_p95_ns",
                     "fff_over_overwrite_p50", "reference_over_overwrite_p50"])
    baseline = {}
    for path in paths:
        target = path.name.split(".")[0]
        for key, seed, totals, batches, modes in measurements(path, overwrite=True):
            if baseline.setdefault((seed, key), batches) != batches:
                raise ValueError(f"Inconsistent input batches in {path} for {key}")
            for mode, values, sizes in modes:
                ref, normal, overwrite = zip(*values)
                times = [[t / n for t, n in zip(col, sizes)] for col in (ref, normal, overwrite)]
                writer.writerow([target, seed, *key, reference(key[0]), mode, *totals.values(),
                                 *(round(median(v), 6) for v in times),
                                 *(round(quantiles(v, n=100)[94], 6) for v in times),
                                 *(round(median(t / o for t, o in zip(col, overwrite)), 6)
                                   for col in (normal, ref))])


def summary(paths, out, publish=False):
    cells = {}
    writer = csv.writer(out, lineterminator="\n")
    writer.writerow(["target", "seed", "type", "profile", "reference", "aggregation",
                     *COUNTS, "reference_p50_ns", "fff_p50_ns", "reference_p95_ns",
                     "fff_p95_ns", "ratio_p50", "fff_wins", "ties"])
    baseline = {}
    for path in paths:
        target = path.name.split(".")[0]
        for _, (typ, profile), mode, cell in read(path):
            key = target, typ, profile, mode
            if key in cells:
                raise ValueError(f"Duplicate series {key}")
            if publish:
                expected = baseline.setdefault((typ, profile), cell["batches"])
                if cell["seed"] != 740 or expected != cell["batches"]:
                    raise ValueError(f"Inconsistent replay for {key}")
            del cell["batches"]
            cells[key] = cell
            ratio = cell["ratio"]
            writer.writerow([target, cell["seed"], typ, profile, reference(typ), mode,
                             *cell["counts"].values(),
                             *(cell[t][p] for p in ("p50", "p95") for t in ("a", "f")),
                             ratio["p50"], ratio["wins"], ratio["ties"]])
    return cells


def check_inputs(cells):
    for target in TARGETS:
        root = ROOT / "hints" / target
        for path in (root / "cases.csv", root / "integers/cases.csv"):
            with path.open() as src:
                for row in csv.DictReader(src):
                    if row["api"] != "from_chars" or row["hints"] not in ("0", "4"):
                        continue
                    key = (target, row["type"], row["profile"], "pairs")
                    counts = cells[key]["counts"]
                    if (any(counts[k] != int(row[k]) for k in ("range", "invalid", "partial"))
                            or counts["written"] + counts["range"] + counts["invalid"] != int(row["count"])):
                        raise ValueError(f"Read/write populations disagree for {key}")


def ident(view, target, typ, profile, mode):
    # Preserve the original two-writer URLs.
    prefix = "" if view == "write" else view + "-"
    return f"{prefix}{target}-{typ}-{profile}-{mode}"


def panel(cells, view, target, typ, profile, mode):
    key = ident(view, target, typ, profile, mode)
    c = cells[target, typ, profile, mode]
    counts = c["counts"]
    def url(t=target, k=typ, p=profile, m=mode, v=view):
        return "#" + ident(v, t, k, p, m)

    def select_type(k):
        floats = "short" if profile == "short" else "mixed"
        return url(k=k, p=floats if k in FLOAT_TYPES else "decimal")

    controls = tabs("Compare", [(url(v=v), " vs ".join(reversed(writers(v, typ))), v == view)
                                for v in VIEWS])
    controls += tabs("Type", [(select_type(k), k, k == typ) for k in TYPES])
    if typ in FLOAT_TYPES:
        controls += tabs("Inputs", [(url(p=p), p.title(), p == profile) for p in ("mixed", "short")])
    controls += tabs("Target", [(url(t=t), label, t == target) for t, label in TARGETS.items()])
    controls += tabs("Show", [(url(m=m), label, m == mode) for m, label in MODES.items()])
    sections = {"plots": "Histograms", "matrix": "All results", "method": "Method", "reproduce": "Replay inputs"}
    toc = "".join(f'<li><a href="#{s}-{key}">{label}</a></li>' for s, label in sections.items())
    headings = "".join(f'<h2 class="{s}-title" id="{s}-{key}">{label}</h2>'
                       for s, label in sections.items() if s != "plots")
    if view == "gain":
        note = ('Both fff functions returned identical text and lengths. '
                '<a href="../index.html#overwrite">to_chars_overwrite</a> can use the unused '
                'part of each 48-byte buffer for wider stores.')
    elif typ in FLOAT_TYPES:
        note = (f'Żmij and fff chose different text for {counts["different"]:,} values. '
                'Both strings round-trip to the same bits.')
        if view == "write" and target + "-one" in TARGETS_ONE:
            control = cells[target + "-one", typ, profile, mode]
            note += f' With both writers in one translation unit the median ratio is {control["ratio"]["p50"]:.3f}×.'
    else:
        note = ""
    if note:
        note = f'<p class="note">{note}</p>'
    hint = " --hint short_numbers" if profile == "short" else ""
    return f'''<div class="panel {view}-{mode}">
<nav class="outline" aria-label="On this page"><p class="nav-label">On this page</p>
<ul><li><a href="#{key}">Settings</a></li>{toc}</ul></nav>
<div class="selection" id="{key}">
<div class="controls">{controls}</div>
<h2 class="baseline" id="plots-{key}">{TARGETS[target]} · {typ} · {profile} <small>{CPUS[target]}</small></h2>
<div class="inputs"><b>{counts["written"]:,} values written</b>
<span>Includes {counts["partial"]:,} successful prefixes</span>
<span>Skipped {counts["range"]:,} range errors and {counts["invalid"]:,} invalid inputs</span></div>
{chart_pair(c["axis"], c["a"], c["f"], c["ratio"], mode, *writers(view, typ), FORMAT_RATIO)}
{note}</div>
{headings}
<div class="reproduce-body">
<p>Preview this input stream and its formatted output. To replay batch <i>b</i>, use <code>--skip</code> with 1,000 × <i>b</i> and <code>--count 1000</code>.</p>
<pre class="command"><code>./fuzz --type {typ}{hint} --seed 740 --count 20 --to-chars</code></pre>
</div></div>'''


def matrix(cells, view, mode):
    rows = []
    writer = "to_chars" if view == "write" else "to_chars_overwrite"
    for typ, profile in INPUTS:
        items = []
        for target in TARGETS:
            ratio = cells[target, typ, profile, mode]["ratio"]["p50"]
            css = "gain" if ratio >= 1 else "loss"
            items.append(f'<td><a class="{css}" href="#{ident(view, target, typ, profile, mode)}">{ratio:.3f}×</a></td>')
        baseline, _ = writers(view, typ)
        rows.append(f'<tr><th scope="row">{typ} · {profile}</th><td>{baseline}</td>{"".join(items)}</tr>')
    columns = "".join(f"<th>{name}</th>" for name in TARGETS.values())
    return f'''<div class="matrix-body {view}-{mode}"><p>Select a ratio to see the distribution. Above 1× favors <code>fff::{writer}</code>.</p>
<div class="scroll"><table class="matrix"><thead><tr><th>Type · inputs</th><th>Reference</th>{columns}</tr></thead>
<tbody>{"".join(rows)}</tbody></table></div></div>'''


TARGETS_ONE = ("arm64-one", "x86_64-one")


def publish():
    dest = DOCS / "benchmarks"
    paths = [ROOT / "format/fuzz" / f"{t}.csv.gz" for t in (*TARGETS, *TARGETS_ONE)]
    with (dest / "format.csv").open("w") as out:
        cells = summary(paths, out, publish=True)
    check_inputs(cells)
    archives = ROOT / "format/overwrite"
    views = {"write": cells, "overwrite": {}, "gain": {}}
    for target in TARGETS:
        for view, (typ, profile), mode, cell in read(archives / f"{target}.csv.gz", overwrite=True):
            key = target, typ, profile, mode
            if cell["seed"] != 740 or cell["counts"] != cells[key]["counts"]:
                raise ValueError(f"Inconsistent overwrite replay for {key}")
            del cell["batches"]
            views[view][key] = cell
    shutil.copyfile(archives / "summary.csv", dest / "overwrite.csv")
    panels = (panel(views[v], v, target, typ, profile, mode)
              for v in VIEWS for target in TARGETS for typ, profile in INPUTS for mode in MODES)
    body = "\n".join([*panels, *(matrix(views[v], v, mode) for v in VIEWS for mode in MODES)])
    template = Path(__file__).with_name("format_report.html").read_text()
    (dest / "format.html").write_text(template.replace("@CONTENT@", body))


if __name__ == "__main__":
    if len(sys.argv) == 1:
        publish()
    elif sys.argv[1] == "--overwrite":
        if len(sys.argv) < 3:
            sys.exit("Expected one or more OVERWRITE=1 .csv.gz files")
        overwrite_summary(map(Path, sys.argv[2:]), sys.stdout)
    else:
        summary(map(Path, sys.argv[1:]), sys.stdout)
