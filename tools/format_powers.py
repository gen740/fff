"""Generate and certify the scaled rounding intervals used by to_chars."""
from pathlib import Path

TABLES = Path('include/fff/detail/tables')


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
with (TABLES / 'format_powers.inc').open('w') as out:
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
    if -bits <= e < 0:
        # In this range the high word alone is exact. The spacing of
        # the tenfold residue exceeds the near-half window of 16.
        assert t % B == 0 and bits + e - q + 1 > 4
    for odd in (0, 1):
        # m = m0 + 2*i. Odd m excludes both endpoints.
        # The smallest exponent also serves all nonzero subnormals.
        m0 = (2 - odd) if e == (-149 if f == 23 else -1074) else (1 << f) + odd
        count = ((2 << f) - m0 + 1) // 2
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
    (TABLES / 'format_grid.inc').write_text('\n'.join(lines)+'\n')


generate_fast_tables()


def generate_digits():
    # Each lookup stores four decimal digits as bytes in reading order.
    lines = ['// Generated and checked by tools/format_powers.py',
             'FFF_DATA uint32_t fff_quad[10000] = {']
    for i in range(0, 10000, 8):
        words = [int.from_bytes(bytes(map(int, f'{j:04d}')), 'little')
                 for j in range(i, i+8)]
        lines.append('  ' + ' '.join(f'0x{word:08x},' for word in words))
    lines += ['};', '#ifdef FFF_APPLE_DIGITS', 'FFF_DATA uint64_t fff_divisors[] = {']
    for base, shift in [(10**4, 66), (10**8, 78), (10**12, 94)]:
        mul = ((1 << shift) + base - 1)//base
        check_floors(10**16, mul, 0, 1 << shift, 1, 0, base)
        lines.append(f'  {mul}ULL,')
    lines += ['};', '#endif', 'typedef struct { uint64_t half, layout; } fff_fixed_scale;']
    lines += ['#ifdef __cplusplus', '#define FFF_TABLE_ALIGN(n) alignas(n)',
              '#else', '#define FFF_TABLE_ALIGN(n) _Alignas(n)', '#endif']
    for width, f in [(8, 23), (16, 52)]:
        lines.append(f'FFF_TABLE_ALIGN(16) FFF_DATA fff_fixed_scale fff_fixed{width}[] = {{')
        for exponent in range(-7, f):
            e = exponent - f
            k = min(width - 1, -1 - ((e * 78913) >> 18))
            shift = -e - k
            assert 0 < shift < 64 and 5**k < 1 << shift
            mul = 5**k << (64 - shift)
            # (2*m + 1) * half gives the upper endpoint exactly.
            half = mul // 2
            assert 2 * half == mul
            if width == 8:
                assert half % (1 << 32) == 0
                assert ((4 << f) - 1) * (half >> 32) < 1 << 64
            dot = width - k
            # The first and last significands bound the packed integer.
            low, high = (1 << f) * mul, ((2 << f) - 1) * mul
            assert ((high + mul//2) >> 64) < 10**width
            if dot > 1:
                assert exponent >= 0 and 10*mul > 1 << 64
                assert low >> 64 >= 10**(5 if width == 8 else 14)
            # A power of two has a narrower lower interval. The exact
            # value is on the selected grid for all these exponents.
            assert low % (1 << 64) == 0
            # Over a factor of two the integer can gain at most one
            # decimal digit. Encode the transition as a borrow in
            # layout - m. Fractions always keep their leading zero.
            def first(n):
                return ((10**n << 64) - mul//2 + mul-1)//mul

            base = 0
            if dot > 1:
                base = int(1 << f < first(width-1))
                base += int(width == 8 and 1 << f < first(width-2))
            cut = min(2 << f, first(width-base)) if base else 2 << f
            layout = (dot << 56) + (base << (f+1)) + cut-1
            for m in (1 << f, cut-1, min(cut, (2 << f)-1), (2 << f)-1):
                z = (m*mul + mul//2) >> 64
                skip = int(z < 10**(width-1)) + int(width == 8 and z < 10**(width-2))
                assert ((layout-m) >> (f+1)) & 3 == (skip if dot > 1 else 0)
            lines.append(f'  {{0x{half:016x}ULL, 0x{layout:016x}ULL}},')
        lines.append('};')
    lines.append('#ifdef FFF_VECTOR_DIGITS')
    # A 16-byte shuffle can start at offset 0, 1 or 2. Align and pad
    # each row so no load crosses a 32-byte boundary.
    lines.append('FFF_TABLE_ALIGN(32) FFF_DATA unsigned char fff_fixed_masks[17][32] = {')
    for dot in range(17):
        mask = list(range(16))
        mask.insert(dot, 255)
        lines.append('  {' + ', '.join(map(str, mask + [255])) + '},')
    # Collect the 8-, 4- and 2-byte stores ending at each block
    # boundary. Only the low three bits of the length are needed.
    lines += ['};', 'FFF_TABLE_ALIGN(16) FFF_DATA unsigned char fff_parts[8][16] = {']
    for n in range(8):
        mask = [n % size + i for size in (8, 4, 2) for i in range(size)]
        lines.append('  {' + ', '.join(map(str, mask + [0, 0])) + '},')
    lines += ['};', '#endif', '#undef FFF_TABLE_ALIGN']
    (TABLES / 'format_quads.inc').write_text('\n'.join(lines)+'\n')


generate_digits()
