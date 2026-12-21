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


def check_floors(count, a, b, d, u, v, w):
    """Check floor((a*i+b)/d) == floor((u*i+v)/w) for 0 <= i < count."""
    # Split at the crossing of two affine functions. On either side,
    # the errors have one sign, so equality of the sums is conclusive.
    slope, offset = a*w-u*d, b*w-v*d
    split = max(0, min(count, -offset // slope + 1)) if slope else 0
    for start, size in ((0, split), (split, count-split)):
        assert floor_sum(size, a, b+start*a, d) == floor_sum(size, u, v+start*u, w)


def factor(e, f, bits):
    # P = 2^e / 10^q in [0.1,1). Here q includes the extra factor of 10. The next finer grid is
    # always fine enough to contain a round-tripping candidate.
    q = (e * 1233 >> 12 if f == 23 else e * 78913 >> 18) + 1
    n, d = 10**max(-q, 0) << max(e, 0), 10**max(q, 0) << max(-e, 0)
    assert n < d <= 10*n
    B = 1 << bits
    t = (n*B*B + d-1)//d
    for odd in (0, 1):
        # m = m0 + 2*i. Odd m excludes both endpoints.
        m0 = (1 << f) + odd
        count = 1 << (f-1)
        h = t//(2*B) - odd
        assert 0 < h < B//2 - 1
        # Smallest allowed integer in [(m-1/2)*P, (m+1/2)*P].
        check_floors(count, 2*t, m0*t + (B-1-h)*B, B*B,
                     4*n, (2*m0-1)*n + 2*d-1 + odd, 2*d)
        # Largest allowed integer.
        check_floors(count, 2*t, m0*t + (h+1)*B, B*B,
                     4*n, (2*m0+1)*n - odd, 2*d)
    return t


def generate_fast_tables():
    # Check the reciprocal divisions used in the packed digit writer.
    for limit, base, mul, shift in [(10**8, 10000, 3518437209, 45),
                                    (10000, 100, 5243, 19), (100, 10, 205, 11),
                                    (100, 10, 3277, 15), (100, 10, 6554, 16)]:
        check_floors(limit, mul, 0, 1 << shift, 1, 0, base)
    lines = ['// Generated and checked by tools/format_powers.py']
    for k, f, bias, ctype in [(64, 52, 1023, 'fff_multiplier'), (32, 23, 127, 'uint64_t')]:
        lines.append(f'FFF_DATA {ctype} fff_grid{k}[] = {{')
        for expo in range(1, 2*bias+1):
            t = factor(expo-bias-f, f, k)
            if k == 64:
                lines.append(f'{{0x{t >> 64:016x}ULL, 0x{t % 2**64:016x}ULL}},')
            else:
                lines.append(f'0x{t:016x}ULL,')
        lines.append('};')
    lines.append('FFF_DATA uint64_t fff_exponents[] = {')
    for power in range(-324, 309):
        text = f'e{power:+03d}'.encode('ascii')
        word = int.from_bytes(text, 'little') | (len(text) << 56)
        lines.append(f'0x{word:016x}ULL,')
    lines.append('};')
    Path('include/fff/format_grid.inc').write_text('\n'.join(lines)+'\n')


generate_fast_tables()


def generate_digits():
    # At most seven digits, with the point after at least one digit.
    lines = ['// Generated and checked by tools/format_powers.py',
             'FFF_DATA uint32_t fff_quad[10000] = {']
    for i in range(0, 10000, 8):
        words = [int.from_bytes(bytes(map(int, f'{j:04d}')), 'little')
                 for j in range(i, i+8)]
        lines.append('  ' + ' '.join(f'0x{word:08x},' for word in words))
    lines += ['};', 'typedef struct { uint64_t mul, low, sep, dot; } fff_write_scale;',
              'FFF_DATA fff_write_scale fff_write_scales[] = {']
    for exponent in range(-7, 17):
        k = max(2, min(6, 6 - ((exponent+1)*1233 >> 12)))
        dot = 7-k
        for f in (23, 52):
            shift = f - exponent - k
            # m*5^k/2^shift. Since 5^k is odd, an endpoint
            # (2*m +/- 1)*5^k/2^(shift+1) cannot be an integer.
            assert 0 < 5**k < 2**shift and shift < 64
            t = 5**k << (64-shift)
            assert t % 2 == 0
            low = (1 << f)*t
            # There can be only one removable leading zero. Below
            # one, keep the zero in the units place. Accepted values
            # are between 0.001 and 99999.99, so fixed always wins.
            assert dot == 1 or low >= 100000 << 64
            assert 1000*low >= (10**k << 64)
            # For an asymmetric power of two the lower endpoint
            # changes. A hit in the wider interval must be exact.
            assert (low + t//2) % (1 << 64) >= t or low % (1 << 64) == 0
        multiplier = 5**k << (64+exponent+k-23)
        bit = 1 << (8*dot)
        lines.append(f'  {{0x{multiplier:016x}ULL, 0x{bit-1:x}ULL, 0x{46*bit:x}ULL, {dot}}},')
    lines.append('};')
    Path('include/fff/format_quads.inc').write_text('\n'.join(lines)+'\n')


generate_digits()
