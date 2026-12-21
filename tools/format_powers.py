"""Generate and certify the scaled rounding intervals used by to_chars."""
from pathlib import Path


def floor_sum(n, a, b, d):
    """Sum floor((a*i + b) / d) for 0 <= i < n by swapping axes."""
    total = 0
    while True:
        x, a = divmod(a, d)
        y, b = divmod(b, d)
        total += x * n * (n - 1) // 2 + y * n
        n, b = divmod(a * n + b, d)
        if not n:
            return total
        d, a = a, d


rows = {}
for e in range(-1074, 972):
    # At a power of two the lower half interval can be narrower.
    for k in (e, e - 1):
        q = (k * 78913) >> 18
        n, d = 10 ** max(-q, 0), 10 ** max(q, 0)
        assert d << max(-k, 0) <= n << max(k, 0) < (10 * d) << max(-k, 0)
        b = (-q * 1741647) >> 19
        a, z = n << max(127 - b, 0), d << max(b - 127, 0)
        upper = (a + z - 1) // z
        assert 2**127 <= upper < 2**128
        shift = 129 - b - e
        # For every 0 < m < 2^56, upper bounds m*2^(e-2)/10^q
        # from above, and upper-1 bounds it strictly from below.
        # Termwise inequalities and equal sums prove every floor exact,
        # including exact integers where the strict floor is one smaller.
        count = 2**56
        num, den = n << max(e - 2, 0), d << max(2 - e, 0)
        assert floor_sum(count, upper, 0, 1 << shift) == floor_sum(count, num, 0, den)
        assert floor_sum(count, upper - 1, 0, 1 << shift) == floor_sum(count, num, den - 1, den) - (count - 1)
        rows[q] = upper

assert sorted(rows) == list(range(-324, 293))
with Path('include/fff/format_powers.inc').open('w') as out:
    out.write('// Generated and checked by tools/format_powers.py\n')
    for q, v in sorted(rows.items()):
        out.write(f'{{0x{v >> 64:016x}ULL, 0x{v % 2**64:016x}ULL}}, // {q}\n')
