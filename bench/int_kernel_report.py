"""Summarize paired integer scanner measurements, keeping length and outcome."""
import csv
import gzip
import sys
from collections import defaultdict
from pathlib import Path
from statistics import median, quantiles


def summarize(path, out, kernels, types, ratios):
    with gzip.open(path, "rt") as f:
        reader = csv.reader(f)
        names = next(reader)[4:]
        if names != kernels:
            raise ValueError((path, names, kernels))
        groups = defaultdict(list)
        for typ, group, rnd, batch, *ns in reader:
            times = list(map(int, ns))
            if len(times) != len(names) or min(times) <= 0:
                raise ValueError((path, typ, group, rnd, batch))
            groups[typ, group].append((int(rnd), int(batch), *times))

    if {t for t, _ in groups} != set(types):
        raise ValueError((path, "missing or unexpected types"))
    for typ, limit in types.items():
        expected = {"all", "whole", "partial", "range"}
        expected.update(str(n) for n in range(1, limit + 1))
        if {g for t, g in groups if t == typ} != expected:
            raise ValueError((path, typ, "missing or unexpected groups"))
    for (typ, group), rows in groups.items():
        batches = 1000 if group == "all" else len(rows) // 9
        if sorted(r[:2] for r in rows) != [(r, b) for r in range(9) for b in range(batches)]:
            raise ValueError((path, typ, group))
        samples = list(zip(*rows))[2:]
        p50 = [median(v) / 1000 for v in samples]
        p95 = [quantiles(v, n=100)[94] / 1000 for v in samples]
        gains = [median(r[i + 2] / r[j + 2] for r in rows) for i, j in ratios]
        out.writerow([path.parent.name, path.name.split(".")[0], typ, group, len(rows),
                      *(round(x, 6) for x in p50 + p95 + gains)])


if __name__ == "__main__":
    root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("results/intel-integers")
    kernels = ["general", "swar", "avx2", "assembly", "selected"]
    types = {"int32": 10, "uint32": 10, "int64": 19, "uint64": 20}
    ratios = [(0, 4), (2, 3), (2, 4)]
    if "--int64" in sys.argv[2:]:
        kernels = ["avx2_16", "asm_16", "avx2_32", "asm_32", "selected"]
        types = {"int64": 19}
        # The earlier comparison predates the separate assembly load.
        first = next((root / "clang").glob("*.csv.gz"))
        with gzip.open(first, "rt") as f:
            if "load_32" in next(csv.reader(f)):
                types["uint64"] = 20
                kernels.insert(4, "load_32")
                ratios = [(0, 5), (2, 3), (2, 5), (2, 4), (4, 3)]
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow(["compiler", "run", "type", "group", "samples"] +
                    [f"{name}_{q}_ns" for q in ("p50", "p95") for name in kernels] +
                    [f"{kernels[i]}_over_{kernels[j]}" for i, j in ratios])
    for compiler in ("clang", "gcc"):
        folder = root / compiler
        if (folder / "times.csv.gz").exists():
            summarize(folder / "times.csv.gz", writer, kernels, types, ratios)
            for file in sorted(folder.glob("rotation-*.csv.gz")):
                summarize(file, writer, kernels, types, ratios)
        if not (folder / "times.csv.gz").exists() or any(folder.glob("offset-*.csv.gz")):
            for offset in (0, 16, 32, 48):
                summarize(folder / f"offset-{offset}.csv.gz", writer, kernels, types, ratios)
