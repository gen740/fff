"""Generate static HTML and inline SVG from the archived hint timings."""

import csv
import gzip
import shutil
import sys
from collections import defaultdict
from itertools import accumulate, product
from pathlib import Path
from statistics import median, quantiles

TARGETS = {"arm64": "ARM64", "x86_64": "x86_64",
           "wasmtime-simd": "Wasmtime SIMD", "wasmtime-swar": "Wasmtime SWAR"}
CPUS = {"arm64": "Apple M3 Max", "x86_64": "Intel Core i9-9880H",
        "wasmtime-simd": "Apple M3 Max", "wasmtime-swar": "Apple M3 Max"}
APIS = {"from_chars": "from_chars", "advanced": "from_chars_advanced"}
MODES = {"pairs": "All 9,000 runs", "batches": "1,000 batch medians"}
FLOAT_TYPES = ("float", "double")
INTEGER_TYPES = ("int32", "uint32", "int64", "uint64")
TYPES = FLOAT_TYPES + INTEGER_TYPES
INTEGER_SAMPLES = {
    "int32": ("0", "-393", "661135248", "49@3"),
    "uint32": ("4", "5164", "548217361", "774!3"),
    "int64": ("83", "-89488", "1485482173611135164", "26!93"),
    "uint64": ("2", "82173", "153732393397", "1!5"),
}
HINTS = ("No hints", "Sign", "Nearest", "Sign + nearest", "Short", "Sign + short",
         "Nearest + short", "Sign + nearest + short")
FLAGS = ("unpredictable_sign", "assume_round_to_nearest", "short_numbers")
COMPARISONS = ((2, 3), (1, 3), (0, 2))
DOCS = Path(__file__).resolve().parents[1] / "docs"
WIDTH, ROUNDS, BATCHES = 1000, 9, 1000
# Each axis is specified in integer units to keep observations on bin edges
# deterministic. Ratio bins use cross multiplication on the paired times.
RATIO = (500, 3000, 25, 1000)


def time_axis(columns):
    # Keep the same bin width for a condition and its controls. Allow extra
    # room for tick rounding. The overflow bin still counts every slow run.
    limit = max(sorted(v)[-1 - len(v) // 200] for v in columns)
    step = 125
    while limit > 240 * step:
        step *= 2
    return 0, 320 * step, step, WIDTH


def histogram(values, axis, denominator=None):
    lo, hi, step, scale = axis
    counts = [0] * ((hi - lo) // step + 2)
    for j, value in enumerate(values):
        v = value if denominator is None else value * scale // denominator[j]
        bucket = 0 if v < lo else len(counts) - 1 if v >= hi else 1 + (v - lo) // step
        counts[bucket] += 1
    assert sum(counts) == len(values)
    xs = [x / y for x, y in zip(values, denominator)] if denominator else [v / scale for v in values]
    return {
        "bins": counts, "p50": round(median(xs), 6),
        "p95": round(quantiles(xs, n=100)[94], 6), "max": round(max(xs), 6),
    }


def summarize(columns, axis):
    times = [histogram(v, axis) for v in columns]
    ratios = []
    # Compare libraries, then compare each parser with its own no-hint run.
    for i, j in COMPARISONS:
        a, b = columns[i], columns[j]
        result = histogram(a, RATIO, b)
        result["wins"] = sum(x > y for x, y in zip(a, b))
        result["ties"] = sum(x == y for x, y in zip(a, b))
        ratios.append(result)
    return dict(times=times, ratios=ratios)


def data_for(root, target, integers):
    folder = root / target
    if integers:
        folder /= "integers"
    data = defaultdict(list)
    with gzip.open(folder / "times.csv.gz", "rt") as f:
        reader = csv.reader(f)
        header = next(reader)
        assert header == [
            "type", "api", "profile", "hints", "round", "batch",
            "ff_control_ns", "fff_control_ns", "ff_ns", "fff_ns",
        ]
        for typ, api, profile, bits, rnd, batch, *ns in reader:
            h = int(bits)
            assert profile == ("decimal" if integers else "short" if h & 4 else "mixed")
            assert 0 <= int(rnd) < ROUNDS and 0 <= int(batch) < BATCHES
            data[typ, api, h].append((int(batch) * ROUNDS + int(rnd), *map(int, ns)))
    with (folder / "summary.csv").open() as f:
        summaries = list(csv.DictReader(f))
    expected = product(INTEGER_TYPES, APIS, [0]) if integers else product(FLOAT_TYPES, APIS, range(8))
    assert set(data) == set(expected)
    assert len(data) == len(summaries)
    with (folder / "cases.csv").open() as f:
        inputs = {(r["type"], r["api"], int(r["hints"])): r for r in csv.DictReader(f)}
    assert inputs.keys() == data.keys()
    for row in summaries:
        typ, api, h = row["type"], row["api"], int(row["bits"])
        corpus = inputs[typ, api, h]
        assert int(corpus["count"]) == WIDTH * BATCHES
        assert int(corpus["range"]) * 10 <= WIDTH * BATCHES
        assert corpus["profile"] == row["profile"]
        if h & 4:
            assert int(corpus["short_ok"]) >= 9 * WIDTH * BATCHES // 10
        raw = sorted(data.pop((typ, api, h)))
        assert len(raw) == BATCHES * ROUNDS
        assert all(i == obs[0] and len(obs) == 5 and min(obs[1:]) > 0 for i, obs in enumerate(raw))
        columns = list(zip(*raw))[1:]
        reduced = [
            [median(col[i:i + ROUNDS]) for i in range(0, len(raw), ROUNDS)]
            for col in columns
        ]
        if integers:
            assert columns[0:2] == columns[2:4]
        axis = time_axis(columns)
        all_pairs = summarize(columns, axis)
        by_batch = summarize(reduced, axis)
        for metric, name in zip(all_pairs["times"], ("ff_control", "fff_control", "fast_float", "fff")):
            for q in ("p50", "p95"):
                assert abs(metric[q] - float(row[f"{name}_{q}_ns"])) <= .000051
        for metric, key in zip(all_pairs["ratios"], ("fff_vs_fast_float", "fff_gain", "fast_float_gain")):
            assert abs(metric["p50"] - float(row[key])) <= .000051
        assert abs(all_pairs["ratios"][0]["wins"] * 100 / len(raw) - float(row["fff_wins_pct"])) <= .000051
        yield dict(target=target, type=typ, api=api, bits=h, axis=axis,
                   pairs=all_pairs, batches=by_batch, corpus=corpus, example=raw[0][3:])


def write_csv(root, cells):
    with (root / "histograms.csv").open("w", newline="") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(["target", "type", "api", "hints", "aggregation", "samples",
                         "fast_float_p50_ns", "fff_p50_ns", "ratio_p50", "fff_wins",
                         "ties", "fast_float_wins", "fff_win_pct", "fast_float_p95_ns",
                         "fff_p95_ns", "fast_float_max_ns", "fff_max_ns",
                         "fast_float_gain", "fff_gain"])
        for c in cells:
            for mode in MODES:
                s = c[mode]
                ratio = s["ratios"][0]
                n = sum(ratio["bins"])
                wins, ties = ratio["wins"], ratio["ties"]
                writer.writerow([c["target"], c["type"], c["api"], c["bits"], mode, n,
                                 s["times"][2]["p50"], s["times"][3]["p50"], ratio["p50"],
                                 wins, ties, n - wins - ties, round(100 * wins / n, 3),
                                 s["times"][2]["p95"], s["times"][3]["p95"],
                                 s["times"][2]["max"], s["times"][3]["max"],
                                 s["ratios"][2]["p50"], s["ratios"][1]["p50"]])


def bars(counts, peak, start=0):
    """A single path per series. One horizontal unit per bin, 100 units high."""
    return "".join(f"M{i} 0v-{n * 100 / peak:.4g}h.9V0Z"
                   for i, n in enumerate(counts, start) if n)


def speed_paths(counts, peak, ties, lo):
    _, _, step, scale = RATIO
    parity = 1 + (scale - lo) // step
    # The bin starting at 1 contains exact ties as well as small gains.
    positive = counts[parity:]
    assert 0 < parity < len(counts) - 1 and positive[0] >= ties
    positive[0] -= ties
    neutral = (f'<path class="tie" d="M{parity} -{positive[0]*100/peak:.4g}'
               f'v-{ties*100/peak:.4g}h.9v{ties*100/peak:.4g}Z"/>') if ties else ""
    return (f'<path class="blue" d="{bars(counts[:parity], peak)}"/>'
            f'<path class="orange" d="{bars(positive, peak, parity)}"/>'
            f'{neutral}<path class="parity" d="M{parity} 0V-100"/>')


def plot_window(axis, series, ratio):
    """Start time at zero, keep parity visible for ratios and retain outliers."""
    lo, hi, step, scale = axis
    # Index 0 is the underflow bin. The last bin includes the upper limit.
    def edge(values):
        total = sum(values)
        return next(i for i, n in enumerate(accumulate(values)) if n * 200 > total)

    bins = [s["bins"] for s in series]
    end = hi - (min(edge(v[::-1]) for v in bins) - 1) * step
    start = 0
    if ratio:
        start = lo + (min(edge(v) for v in bins) - 1) * step
        start, end = min(scale, start), max(scale, end)
    tick = next(t for t in (100, 200, 250, 500, 1000, 2000, 5000, 10000, 20000, 40 * step)
                if t % step == 0 and t * 7 >= end - start + 6 * step)
    start = max(lo, (start - 3 * step) // tick * tick)
    end = min(hi, -(-(end + 3 * step) // tick) * tick)
    first, last = 1 + (start - lo) // step, 1 + (end - lo) // step
    # A time plot has no underflow bar. Its first bin begins at the y-axis.
    if ratio:
        vectors = [[sum(v[:first]), *v[first:last], sum(v[last:])] for v in bins]
    else:
        assert start == lo == 0 and all(v[0] == 0 for v in bins)
        vectors = [[*v[1:last], sum(v[last:])] for v in bins]
    for before, after in zip(bins, vectors):
        assert sum(before) == sum(after)
    return start, end, tick, vectors


def plot(axis, series, ratio=False):
    _, _, step, scale = axis
    lo, hi, tick, vectors = plot_window(axis, series, ratio)
    offset = 1 if ratio else 0
    size = (hi - lo) // step + 1 + offset
    n = sum(vectors[0])
    assert all(len(v) == size and sum(v) == n for v in vectors)
    top = 4 * ((100 * max(map(max, vectors)) + 4 * n - 1) // (4 * n))
    peak = n * top / 100
    unit = "×" if ratio else " ns"
    label = "Paired speedup" if ratio else "Mean time per conversion"
    left, right, floor, height = 43, 483, 205, 168
    dx = (right - left) / size

    def x(value):
        return left + dx * (offset + (value - lo) / step)

    def text(xpos, ypos, value, anchor="middle"):
        return f'<text x="{xpos:.1f}" y="{ypos}" text-anchor="{anchor}">{value}</text>'

    items = [
        f'<svg viewBox="0 0 506 257" role="img" aria-label="{label}, {n:,} observations">',
        text(1, 18, "Share of measurements", "start"),
        text(right, 18, f"Bin width {step / scale:g}{unit}", "end"),
    ]
    for k in range(5):
        y = floor - k * height // 4
        items.append(f'<path class="rule" d="M{left} {y}H{right}"/>')
        items.append(text(left - 6, y + 4, f"{k * top // 4}%", "end"))
    for value in range((lo + tick - 1) // tick * tick, hi + 1, tick):
        tail = "≥" if not ratio and value == hi and any(v[-1] for v in vectors) else ""
        items.append(text(x(value), floor + 18, f"{tail}{value / scale:g}" + ("×" if ratio else "")))
    items.append(f'<g transform="translate({left} {floor}) scale({dx:.6f} {height / 100})">')
    if ratio:
        items.append(speed_paths(vectors[0], peak, series[0]["ties"], lo))
    else:
        for color, counts in zip(("blue", "orange"), vectors):
            items.append(f'<path class="{color}" d="{bars(counts, peak)}"/>')
    items.append('</g>')
    if not ratio:
        for color, metric in zip(("blue", "orange"), series):
            pos = x(metric["p50"] * scale)
            if left <= pos <= right:
                items.append(f'<path class="median {color}" d="M{pos:.2f} {floor}v-{height}"/>')
    items.append(text((left + right) / 2, 248, "Nanoseconds per conversion" if not ratio else "Time ratio · 1× means equal time"))
    return "".join(items) + "</svg>"


def charts(cell, mode, comparison=0):
    s = cell[mode]
    i, j = COMPARISONS[comparison]
    a, b = s["times"][i], s["times"][j]
    r = s["ratios"][comparison]
    name_a, name_b = ("No hint", "Hinted") if comparison else ("fast_float", "fff")
    return chart_pair(cell["axis"], a, b, r, mode, name_a, name_b)


def chart_pair(axis, a, b, r, mode, name_a, name_b, ratio_axis=RATIO):
    n = sum(r["bins"])
    wins, ties = r["wins"], r["ties"]
    other = n - wins - ties
    unit = "runs" if mode == "pairs" else "batches"
    return f'''<div class="charts">
<figure>
  <figcaption>Time per conversion <small>Faster on the left</small></figcaption>
  <div class="legend"><span class="blue">{name_a} <b>{a["p50"]:.3f} ns</b></span>
    <span class="orange">{name_b} <b>{b["p50"]:.3f} ns</b></span></div>
  {plot(axis, [a, b])}
  <div class="foot">Dashed lines show medians. The 95th percentile is
  <b class="blue">{a["p95"]:.3f} ns</b> for {name_a} and <b class="orange">{b["p95"]:.3f} ns</b> for {name_b}.</div>
</figure>
<figure>
  <figcaption>Median speedup <strong>{r["p50"]:.3f}×</strong></figcaption>
  <div class="legend"><span class="blue">{name_a} faster <b>{100 * other / n:.1f}%</b></span>
    <span class="orange">{name_b} faster <b>{100 * wins / n:.1f}%</b></span></div>
  {plot(ratio_axis, [r], True)}
  <div class="foot">Each ratio divides {name_a} time by {name_b} time.
  <b class="orange">{name_b}</b> finished first in <b>{wins:,}</b> of {n:,} {unit} ({ties:,} {"tie" if ties == 1 else "ties"}).</div>
</figure>
</div>'''


def input_examples(cell):
    # Selected from ./fuzz --seed 740 with the corresponding type and hint.
    if cell["type"] in INTEGER_TYPES:
        sample = INTEGER_SAMPLES[cell["type"]]
        label = "Decimal inputs"
    elif cell["bits"] & 4:
        sample = ("4", "-7.8", "1.7", "818728320", "9992!4")
        label = "Short inputs"
    elif cell["type"] == "float":
        sample = ("8", "-153732.393", "8.407e+29", "-13@5674")
        label = "Mixed inputs"
    else:
        sample = ("-8", "1537323.9339716708", "4.8e-166", "8.8468@1")
        label = "Mixed inputs"
    strings = " ".join(f"<code>{x}</code>" for x in sample)
    prefix = sample[-1].replace("!", "@").split("@")[0]
    return (f'<div class="inputs"><b>{label}</b> {strings} '
            f'<span>The last example stops after <code>{prefix}</code>.</span></div>')


def reading_example(cell, mode):
    """Explain one actual bar in the fff histogram, using the same bin edges."""
    counts = cell[mode]["times"][3]["bins"]
    lo, _, step, scale = cell["axis"]
    k = max(range(1, len(counts) - 1), key=counts.__getitem__)
    x = lo + (k - 1) * step
    n = sum(counts)
    label = "runs" if mode == "pairs" else "batches"
    metric = "mean" if mode == "pairs" else "median of nine batch means"
    return (f'<p class="explanation">The <b>tallest orange bar</b> in the time plot covers '
            f'{counts[k]:,} of {n:,} {label} ({100 * counts[k] / n:.1f}%). '
            f'The {metric} for fff was at least {x / scale:g} ns '
            f'and less than {(x + step) / scale:g} ns per conversion.</p>')


def link(href, label, active=False, title=""):
    here = ' aria-current="page"' if active else ""
    tooltip = f' title="{title}"' if title else ""
    return f'<a href="{href}"{here}{tooltip}>{label}</a>'


def tabs(title, choices):
    return (f'<nav class="choices" aria-label="{title}"><span>{title}</span>'
            + "".join(link(*choice) for choice in choices) + '</nav>')


def hint_label(bits):
    return " + ".join(name for i, name in enumerate(FLAGS) if bits & (1 << i)) or "No hints"


def condition_label(typ, bits):
    return "Base 10" if typ in INTEGER_TYPES else hint_label(bits)


def report_id(target, typ, api, bits, mode):
    # Keep the original overview links for the default ARM64 example.
    if (target, typ, bits) == ("arm64", "float", 0):
        return f"{api}-{mode}"
    return f"{target}-{typ}-{api}-{bits}-{mode}"


def filters(cell, mode, *, table=False):
    target, typ, api, h = (cell[k] for k in ("target", "type", "api", "bits"))

    def href(t=target, kind=typ, a=api, bits=h, m=mode):
        return ("#matrix-" if table else "#") + report_id(t, kind, a, bits, m)

    shared = (tabs("API", [(href(a=a), name, a == api) for a, name in APIS.items()])
              + tabs("Show", [(href(m=m), name, m == mode) for m, name in MODES.items()]))
    if table:
        return shared
    types = tabs("Type", [(href(kind=t, bits=0 if t in INTEGER_TYPES else h), t, t == typ)
                          for t in TYPES])
    targets = tabs("Target", [(href(t=t), name, t == target, CPUS[t]) for t, name in TARGETS.items()])
    hints = "" if typ in INTEGER_TYPES else tabs(
        "Hints", [(href(bits=i), name, i == h, hint_label(i)) for i, name in enumerate(HINTS)])
    return types + targets + shared + hints


def matrix(cells, api, mode):
    def score(target, typ, h):
        ratio = cells[target, typ, api, h][mode]["ratios"][0]["p50"]
        href = "#" + report_id(target, typ, api, h, mode)
        label = f'{TARGETS[target]} · {typ} · {condition_label(typ, h)} · {ratio:.3f}×'
        css = "loss" if ratio < 1 else "gain"
        return (f'<td><a class="{css}" href="{href}" title="{label}" aria-label="{label}">'
                f'{ratio:.3f}×</a></td>')

    head = "".join(f'<th scope="colgroup" colspan="2">{name}</th>' for name in TARGETS.values())
    types = "".join(f'<th scope="col">{t}</th>' for t in FLOAT_TYPES) * len(TARGETS)
    rows = []
    for h, mask in enumerate(HINTS):
        row = [f'<tr><th scope="row" title="{hint_label(h)}">{mask}</th>',
               f'<td>{"Short" if h & 4 else "Mixed"}</td>']
        row.extend(score(t, typ, h) for t, typ in product(TARGETS, FLOAT_TYPES))
        rows.append("".join(row) + '</tr>')
    int_head = "".join(f'<th scope="col">{name}</th>' for name in TARGETS.values())
    int_rows = []
    for typ in INTEGER_TYPES:
        values = "".join(score(t, typ, 0) for t in TARGETS)
        int_rows.append(f'<tr><th scope="row">{typ}</th>{values}</tr>')
    return f'''<div class="matrix-body {api}-{mode}">
<p class="narrow">Scroll sideways to compare all targets.</p>
<h3>Decimal integers</h3>
<div class="scroll" role="region" aria-label="Speedup by integer type" tabindex="0">
<table class="matrix integers">
<thead><tr><th scope="col">Type</th>{int_head}</tr></thead>
<tbody>
{chr(10).join(int_rows)}
</tbody>
</table>
</div>
<h3>Floating point</h3>
<div class="scroll" role="region" aria-label="Speedup by hint and type" tabindex="0">
<table class="matrix floats">
<thead><tr><th scope="col" rowspan="2">Hints</th><th scope="col" rowspan="2">Input</th>{head}</tr>
<tr>{types}</tr></thead>
<tbody>
{chr(10).join(rows)}
</tbody>
</table>
</div>
</div>'''


def crossovers(cells):
    changes = []
    for (target, typ, api, h), cell in cells.items():
        a, b = (cell[m]["ratios"][0]["p50"] for m in MODES)
        if (a - 1) * (b - 1) < 0:
            links = [link("#" + report_id(target, typ, api, h, mode), f"{score:.3f}×")
                     for mode, score in zip(MODES, (a, b))]
            label = "Base 10" if typ in INTEGER_TYPES else HINTS[h]
            changes.append(f'<li>{TARGETS[target]} · {typ} · <code>{APIS[api]}</code> · '
                           f'{label} &nbsp; {links[0]} → {links[1]}</li>')
    if not changes:
        return ""
    return ('<div class="changes-body"><p>These comparisons change direction when '
            'you take each batch’s median first. Open either ratio to inspect its distribution. '
            'The first uses all pairs and the second uses batch medians.</p><ul>'
            + "".join(changes) + "</ul></div>")


def panel(cell, mode, has_changes):
    target, typ, api, h = (cell[k] for k in ("target", "type", "api", "bits"))
    key = report_id(target, typ, api, h, mode)

    def anchor(section):
        if key == "from_chars-pairs" and section in ("method", "inputs", "reproduce"):
            return section
        return f"{section}-{key}"

    # Each fragment identifies both a section and a selection. The four table
    # bodies and the method text are shared across views through CSS Grid.
    sections = {"matrix": "Speedup by type and hint"}
    if has_changes:
        sections["changes"] = "Results that cross 1×"
    sections.update(method="How to read the histograms", inputs="What the parsers saw",
                    reproduce="Reproduce the plots")
    headings = "".join(f'<h2 class="{s}-title" id="{anchor(s)}">{name}</h2>'
                       for s, name in sections.items())
    toc = [(key, "Settings"), (anchor("plots"), "Histograms")]
    if h:
        toc.append((anchor("controls"), "Hint comparisons"))
    toc.extend((anchor(s), name) for s, name in sections.items())
    outline = "".join(f'<li>{link("#" + dest, name)}</li>' for dest, name in toc)

    extra = ""
    if h:
        extra = f'<h3 id="{anchor("controls")}">Hint comparisons</h3>'
        for i, parser in enumerate(("fff", "fast_float"), 1):
            gain = cell[mode]["ratios"][i]["p50"]
            extra += f'''<details>
<summary>{parser} with and without hints <b>{gain:.3f}×</b></summary>
<p class="note">Same inputs, same parser. Values above 1× favor the hinted call.</p>
{charts(cell, mode, i)}
</details>'''
    return f'''<div class="panel {api}-{mode}">
<nav class="outline" aria-label="On this page">
<p class="nav-label">On this page</p><ul>{outline}</ul>
</nav>
<div class="selection" id="{key}">
<div class="controls">{filters(cell, mode)}<a class="jump" href="#matrix-{key}">All conditions ↓</a></div>
<h2 class="baseline" id="{anchor("plots")}">{TARGETS[target]} · {typ} · {condition_label(typ, h)} <small>{CPUS[target]}</small></h2>
{input_examples(cell)}
{charts(cell, mode)}
{reading_example(cell, mode)}
{extra}
</div>
{headings}
<div class="matrix-options">
<p class="note">Select a number to open its histograms. Above 1×, fff is faster. Below 1×, fast_float is faster.</p>
<div class="controls">{filters(cell, mode, table=True)}<a class="jump" href="#{key}">Histograms ↑</a></div>
</div>
</div>'''


def write_pages(out, cells):
    template = Path(__file__).with_name("hint_report.html").read_text()
    method = Path(__file__).with_name("hint_method.html").read_text()
    short_counts = {(int(c["corpus"]["short_ok"]), int(c["corpus"]["partial"]))
                    for c in cells.values() if c["bits"] & 4}
    (short, partial), = short_counts
    ff, fff = cells["arm64", "float", "from_chars", 0]["example"]
    method = (method.replace("@SHORT@", f"{short:,}").replace("@PARTIAL@", f"{partial:,}")
              .replace("@REST@", f"{WIDTH * BATCHES - short - partial:,}")
              .replace("@FF@", f"{ff:,}").replace("@FFF@", f"{fff:,}")
              .replace("@RATIO@", f"{ff/fff:.3f}"))
    changes = crossovers(cells)
    panels = (panel(cells[t, typ, a, h], m, bool(changes))
              for t, typ, a in product(TARGETS, TYPES, APIS)
              for h in range(1 if typ in INTEGER_TYPES else 8) for m in MODES)
    tables = (matrix(cells, api, mode) for api, mode in product(APIS, MODES))
    notes = f'''<div class="matrix-notes">
<p class="key"><b>Sign</b> = unpredictable_sign &nbsp; <b>Nearest</b> = assume_round_to_nearest &nbsp; <b>Short</b> = short_numbers</p>
<p class="note">Rows marked Short use different inputs. {100 * short / (WIDTH * BATCHES):.2f}% are complete decimals of at most eight bytes. To measure the effect of a hint on identical inputs, select its speedup and expand the comparison with hints turned off.</p>
</div>'''
    body = "\n".join([*panels, *tables, notes, changes, method])
    (out / "index.html").write_text(template.replace("@CONTENT@", body))


def main(root, dest):
    cells = {(target, c["type"], c["api"], c["bits"]): c
             for target in TARGETS for integers in (False, True)
             for c in data_for(root, target, integers)}
    for (target, typ, api, bits), cell in cells.items():
        assert cell["corpus"] == cells["arm64", typ, api, bits]["corpus"], target
    out = dest / "benchmarks"
    out.mkdir(parents=True, exist_ok=True)
    if dest.resolve() != DOCS:
        (dest / "stylesheets").mkdir(exist_ok=True)
        for filename in ("index.html", "stylesheets/fff.css", "favicon.svg", "social.png"):
            shutil.copyfile(DOCS / filename, dest / filename)
    write_csv(out, cells.values())
    write_pages(out, cells)
    print(f"Verified {len(cells)} conditions against summary.csv and wrote {out / 'index.html'}")


if __name__ == "__main__":
    if not __debug__:
        sys.exit("Run without -O so the archived data checks are enabled.")
    if len(sys.argv) == 1:
        main(DOCS.parent / "results/hints", DOCS)
    elif len(sys.argv) == 3:
        main(Path(sys.argv[1]), Path(sys.argv[2]))
    else:
        sys.exit("usage: python3 bench/hint_histograms.py [RESULTS_DIR DOCS_DIR]")
