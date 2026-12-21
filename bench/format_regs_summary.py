"""Summarize shuffled, matched runs from format_regs.sh."""
import csv
import gzip
import statistics
import sys
from pathlib import Path


def read(path):
    groups = {}
    opener = gzip.open if path.suffix == '.gz' else open
    with opener(path, 'rt') as src:
        rows = csv.DictReader(src)
        writers = rows.fieldnames[4:]
        for row in rows:
            samples = groups.setdefault((row['type'], row['input']), {})
            key = int(row['round']), int(row['batch'])
            if key in samples:
                raise ValueError(f'{path}: duplicate {key}')
            times = [int(row[k]) for k in writers]
            if min(times) <= 0:
                raise ValueError(f'{path}: invalid time')
            samples[key] = times
    if len(groups) != 12:
        raise ValueError(f'{path}: incomplete run')
    first = next(iter(groups.values()))
    rounds, batches = map(max, zip(*first))
    expected = {(i, j) for i in range(rounds + 1) for j in range(batches + 1)}
    for (kind, corpus), samples in groups.items():
        if set(samples) != expected:
            raise ValueError(f'{path}: incomplete {kind} {corpus}')
        ns = dict(zip(writers, zip(*samples.values())))
        for name, values in ns.items():
            p50 = statistics.median(values)
            p95 = sorted(values)[(len(values) * 95 - 1) // 100]
            ratios = [statistics.median(a / b for a, b in zip(ns[base], values))
                      for base in ('intrinsic', 'intrin_new', 'packed')]
            yield [path.name.split('.')[0], kind, corpus, name, len(values),
                   f'{p50 / 1000:.4f}', f'{p95 / 1000:.4f}',
                   *(f'{v:.4f}' for v in ratios)]


if __name__ == '__main__':
    out = csv.writer(sys.stdout, lineterminator='\n')
    out.writerow(['host', 'type', 'input', 'writer', 'pairs', 'p50_ns', 'p95_ns',
                  'intrinsic_over_writer', 'intrin_new_over_writer', 'packed_over_writer'])
    for arg in sys.argv[1:]:
        out.writerows(read(Path(arg)))
