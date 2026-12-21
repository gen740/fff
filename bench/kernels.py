"""Paired C11 kernel measurements, with ns/token and reference/candidate ratios."""
import csv
import sys
from collections import defaultdict
from pathlib import Path
from statistics import quantiles


def quartiles(values):
    return [round(x, 5) for x in quantiles(values, n=4, method="inclusive")]


def report(root):
    with (root / "summary.csv").open("w", newline="") as out:
        writer = csv.writer(out)
        writer.writerow(["type", "case", "mode", "kernel", "reference", "pairs",
                         "ns_q1", "ns_median", "ns_q3",
                         "speedup_q1", "speedup_median", "speedup_q3"])
        for typ in ("double", "float", "int", "uint"):
            path = root / (typ + ".csv")
            if not path.exists():
                continue
            samples = defaultdict(lambda: defaultdict(dict))
            with path.open() as src:
                for r in csv.DictReader(src):
                    pairs = samples[r["case"], r["mode"]]
                    pair = pairs[r["round"], r["batch"]]
                    if r["kernel"] in pair or float(r["ns"]) <= 0:
                        raise ValueError(r)
                    pair[r["kernel"]] = float(r["ns"])
            for (case, mode), pairs in samples.items():
                kernels = ["pure", "intrin", "asm", "mask", "stops", "block",
                           "blockasm", "matched", "tuned"]
                if typ == "double":
                    kernels.append("whole")
                for kernel in kernels:
                    ns = [p[kernel] for p in pairs.values()]
                    controls = ["intrin"]
                    if kernel == "stops":
                        controls.append("mask")
                    if kernel == "blockasm":
                        controls.append("block")
                    if kernel in ("tuned", "whole") and typ in ("float", "double"):
                        controls.append("matched")
                    for control in controls:
                        ratios = [p[control] / p[kernel] for p in pairs.values()]
                        writer.writerow([typ, case, mode, kernel, control, len(ns),
                                         *quartiles(ns), *quartiles(ratios)])


if __name__ == "__main__":
    report(Path(sys.argv[1]))
