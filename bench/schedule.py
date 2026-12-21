"""Link C kernels together for randomized paired schedule trials on ARM64."""

import csv
from collections import defaultdict
from itertools import product
import os
import random
from pathlib import Path
import shlex
from statistics import quantiles
import subprocess
import sys

root = Path(sys.argv[1])
experiments = subprocess.check_output(
    ["sh", "bench/experiments/headers.sh", root], text=True
).strip()


# The digit and point masks can be computed independently. Each list
# is a dependency chain. The last two operations on mask require both.
def orders(count):
    rng = random.Random(740)
    found = set()
    while len(found) < count:
        point = [
            "cmeq %2.16b,%8.16b,%11.16b",
            "shrn %2.8b,%2.8h,#4",
            "fmov %4,%d2",
            "neg %5,%4",
            "and %5,%5,%4",
        ]
        digit = [
            "sub %0.16b,%8.16b,%9.16b",
            "cmhi %1.16b,%0.16b,%10.16b",
            "shrn %1.8b,%1.8h,#4",
            "fmov %3,%d1",
            "and %3,%3,%12",
        ]
        first = ["rbit %6,%3", "clz %6,%6"]
        end = ["bic %7,%3,%5", "rbit %7,%7", "clz %7,%7"]
        code = []
        while point or digit or first or end:
            ready = [point, digit]
            if not digit:
                ready.append(first)
                if not point:
                    ready.append(end)
            code.append(rng.choice([q for q in ready if q]).pop(0))
        text = "".join('"' + op + '\\n"\n' for op in code)
        if text not in found:
            found.add(text)
            yield text


phase = os.getenv("PHASE", "grid")
runs = {
    "firstdot": "MASK FIRST_DOT",
    "previous": "STOPS=2",
    "intrinsic": "MASK",
    "candidate": "STOPS=10",
}
if phase == "integer":
    runs = {
        "previous": "" if "PREVIOUS_INCLUDE" in os.environ else "INT_KERNEL=0",
        "pure": "PURE_C INT_KERNEL=1",
        "swar": "INT_KERNEL=1",
        "matched": "INT_KERNEL=2",
        "hand": "INT_KERNEL=3",
        "selected": "",
    }
elif phase == "final":
    runs.update(
        oldfull="WHOLE MASK",
        carry="CHAIN=1 STOPS=10 RUN64=4 OVERLAP",
        matched="MASK FIRST_DOT PLANES RUN64=4 OVERLAP",
        selected="",
        tailasm="STOPS=10 PLANES RUN64=3 OVERLAP",
        oneplane="STOPS=10 RUN64=4 OVERLAP",
        orn="STOPS=11 PLANES RUN64=4 OVERLAP",
        reduction="STOPS=10 PLANES RUN64=4 OVERLAP EXPERIMENTAL_ASM",
    )
elif phase == "weights":
    runs = {"previous": "STOPS=10 PLANES RUN64=4 OVERLAP"}
    for k in range(1, 5):
        runs[f"w{k}"] = f"STOPS=10 PLANES RUN64=4 OVERLAP WEIGHTED={k}"
elif phase == "grid":
    runs.update(chain="CHAIN STOPS=10", nibble="NIBBLE", oldfull="WHOLE MASK")
    for sched, plane, reduce in product(range(2, 14), range(2), range(2)):
        runs[f"s{sched}p{plane}r{reduce}"] = (
            f"STOPS={sched}" + " PLANES" * plane + " EXPERIMENTAL_ASM" * reduce
        )
elif phase == "long":
    for k, overlap in product(range(1, 5), range(2)):
        runs[f"t{k}o{overlap}"] = f"STOPS=10 RUN64={k}" + " OVERLAP" * overlap
elif phase == "tails":
    for k in range(1, 4):
        runs[f"tail{k}"] = f"STOPS=10 RUN64={k}"
        runs[f"chain{k}"] = f"STOPS=10 CHAIN={k}"
    runs["planes"] = "STOPS=10 PLANES"
    runs["oldfull"] = "WHOLE MASK"
elif phase == "orders":
    for i, text in enumerate(orders(64)):
        name = f"perm{i:02}"
        (root / (name + ".inc")).write_text(text)
        runs[name] = f'STOPS=10 ARM_ORDER="{name}.inc"'
else:
    raise ValueError(phase)
flags = ["-O3", "-Iinclude", os.getenv("ARCH", "-mcpu=native")]
if phase == "integer":
    kind = os.getenv("PRECISION", "int")
    if kind not in ("int", "uint", "int32", "uint32"):
        raise ValueError(kind)
    flags.extend(["-DFFF_INT_EXTENDED", "-DFFF_" + kind.upper()])
elif os.getenv("PRECISION") == "float":
    runs.pop("oldfull", None)
    runs.pop("carry", None)
    if phase == "final":
        runs["forceasm"] = "STOPS=10 PLANES RUN64=4 OVERLAP"
    flags.append("-DFFF_FLOAT")
objects = []
for name, config in runs.items():
    obj = root / (name + ".o")
    objects.append(obj)
    opts = ["-DFFF_" + x for x in config.split()]
    if name != "selected":
        opts.insert(0, "-I" + experiments)
    if phase == "integer":
        if name == "previous" and "PREVIOUS_INCLUDE" in os.environ:
            opts.insert(0, "-I" + os.environ["PREVIOUS_INCLUDE"])
    elif name != "selected":
        opts += ["-DFFF_FUSED", "-DFFF_BLOCK64"]
    subprocess.run(
        [
            os.getenv("CC", "clang"),
            "-std=c11",
            *opts,
            *flags,
            "-DKERNEL=" + name,
            "-I" + str(root),
            "-c",
            "bench/kernel.c",
            "-o",
            obj,
        ],
        check=True,
    )
(root / "variants.inc").write_text("".join(f"CANDIDATE({n})\n" for n in runs))
subprocess.run(
    [
        os.getenv("CXX", "clang++"),
        "-std=c++20",
        *flags,
        "-I" + str(root),
        '-DFFF_CANDIDATES="variants.inc"',
        "-DFFF_C_BENCH",
        "-DFFF_ROUNDTRIP",
        "bench/bench.cpp",
        *objects,
        "-o",
        root / "run",
    ],
    check=True,
)
with (root / "raw.csv").open("w") as output:
    subprocess.run(
        [
            *shlex.split(os.getenv("PIN", "")),
            root / "run",
            os.getenv("ROUNDS", "5"),
            *sys.argv[2:],
        ],
        stdout=output,
        check=True,
    )
samples = defaultdict(lambda: defaultdict(dict))
with (root / "raw.csv").open() as src:
    for r in csv.DictReader(src):
        samples[r["case"], r["mode"]][r["round"], r["batch"]][r["kernel"]] = float(
            r["ns"]
        )
with (root / "summary.csv").open("w", newline="") as out:
    w = csv.writer(out)
    header = "case mode kernel pairs ns_q1 ns ns_q3 gain_q1 gain gain_q3"
    if "matched" in runs:
        header += " matched_q1 matched_gain matched_q3"
    w.writerow(header.split())
    for (case, mode), pairs in samples.items():
        for name in runs:
            ns = [p[name] for p in pairs.values()]
            speed = [p["previous"] / p[name] for p in pairs.values()]
            controls = [ns, speed]
            if "matched" in runs:
                controls.append([p["matched"] / p[name] for p in pairs.values()])
            w.writerow(
                [
                    case,
                    mode,
                    name,
                    len(ns),
                    *[
                        round(v, 5)
                        for seq in controls
                        for v in quantiles(seq, method="inclusive")
                    ],
                ]
            )
