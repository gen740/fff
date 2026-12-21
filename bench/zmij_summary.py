"""Summarize bench/zmij.sh runs. Each timed batch has 1,000 values."""
import csv
import gzip
import statistics
import sys
from pathlib import Path


def read(path):
    groups = {}
    opener = gzip.open if path.suffix == '.gz' else open
    with opener(path, 'rt') as src:
        for r in csv.DictReader(src):
            samples = groups.setdefault((r['type'], r['input']), {})
            key = int(r['round']), int(r['batch'])
            if key in samples:
                raise ValueError(f'{path}: duplicate {key}')
            samples[key] = int(r['zmij_ns']), int(r['fff_ns'])
    expected = {(i, j) for i in range(9) for j in range(1000)}
    if len(groups) != 12 or any(set(data) != expected for data in groups.values()):
        raise ValueError(f'{path}: incomplete run')
    return {key: list(data.values()) for key, data in groups.items()}


def summarize(label, groups, out):
    for (kind, corpus), pairs in groups.items():
        z, f = zip(*pairs)
        ratios = [a / b for a, b in pairs]
        times = []
        for series in (z, f):
            p95 = sorted(series)[len(pairs) * 95 // 100 - 1]
            times.extend([statistics.median(series) / 1000, p95 / 1000])
        out.writerow([label, kind, corpus, len(pairs),
                      *(f'{v:.4f}' for v in times), f'{statistics.median(ratios):.4f}',
                      sum(a > b for a, b in pairs), sum(a == b for a, b in pairs)])


if __name__ == '__main__':
    writer = csv.writer(sys.stdout, lineterminator='\n')
    writer.writerow(['run', 'type', 'input', 'pairs', 'zmij_p50_ns', 'zmij_p95_ns',
                     'fff_p50_ns', 'fff_p95_ns', 'median_zmij_over_fff', 'fff_wins', 'ties'])
    pooled = {}
    for arg in sys.argv[1:]:
        path = Path(arg)
        groups = read(path)
        label = path.name.split('.')[0]
        summarize(label, groups, writer)
        host, _, variant = label.rpartition('-')
        if variant in ('run1', 'run2', 'run3'):
            total = pooled.setdefault(host, {})
            for key, pairs in groups.items():
                total.setdefault(key, []).extend(pairs)
    for host, total in pooled.items():
        summarize(host + '-pooled', total, writer)
