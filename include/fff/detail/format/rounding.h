// Exact shortest conversion, including constant evaluation and tight buffers.

typedef struct {
  uint64_t hi, lo;
} fff_multiplier;
FFF_DATA fff_multiplier fff_write_factors[] = {
#include "../tables/format_powers.inc"
};

// For a nonzero m, calculate floor(m * 2^(e-2) / 10^q). Subtracting
// one from the table entry gives the strict floor (ceil minus one).
// tools/format_powers.py verifies both bounds over all m < 2^56.
FFF_CX uint64_t fff_scaled(fff_multiplier t, unsigned shift, uint64_t m,
                           bool strict) {
  t.hi -= strict && t.lo == 0;
  t.lo -= strict;
  uint64_t a = fff_high_product(t.lo, m);
  uint64_t b = t.hi * m + a;
  uint64_t c = fff_high_product(t.hi, m) + (b < a);
  return shift >= 128 ? c >> (shift - 128)
                      : (c << (128 - shift)) | (b >> (shift - 64));
}

typedef struct {
  uint64_t digits;
  int q;
} fff_decimal_rep;
FFF_CX fff_decimal_rep fff_shortest(uint64_t m, int e, bool narrow) {
  // Choose a decimal step no wider than the binary rounding interval.
  // At a normal power of two, the predecessor can be half as far away.
  int q = (((e - (int)narrow) * 78913 + 400 * 262144) >> 18) - 400;
  int b = (((-q) * 1741647 + 1200 * 524288) >> 19) - 1200;
  unsigned shift = (unsigned)(129 - b - e);
  fff_multiplier t = fff_write_factors[324 + q];
  bool even = (m & 1) == 0;
  uint64_t lo = fff_scaled(t, shift, 4 * m - 2 + narrow, even) + 1;
  uint64_t hi = fff_scaled(t, shift, 4 * m + 2, !even);
  uint64_t twice = fff_scaled(t, shift, 8 * m, false);
  uint64_t v = twice / 2;
  bool up = (twice & 1) != 0;
  bool exact = twice != fff_scaled(t, shift, 8 * m, true);
  bool tie = up && exact;
  bool integer = !up && exact;
  while ((lo + 9) / 10 <= hi / 10) {
    lo = (lo + 9) / 10;
    hi /= 10;
    unsigned last = (unsigned)(v % 10);
    tie = last == 5 && integer;
    integer = last == 0 && integer;
    up = last >= 5;
    v /= 10;
    ++q;
  }
  v += up && (!tie || (v & 1));
  fff_decimal_rep r = {v < lo ? lo : v > hi ? hi : v, q};
  return r;
}

FFF_WRITER_SAVE FFF_COLD_FN fff_to_result fff_write_float_exact(char *p,
                                                                char *end,
                                                                uint64_t raw,
                                                                bool single) {
  int f = single ? 23 : 52;
  int bias = single ? 127 : 1023;
  bool neg = (raw >> (single ? 31 : 63)) != 0;
  unsigned exponent = (unsigned)(raw >> f) & (unsigned)(2 * bias + 1);
  uint64_t fraction = raw & (((uint64_t)1 << f) - 1);
  if (exponent == (unsigned)(2 * bias + 1)) {
    if (end - p < 3 + (int)neg)
      return fff_written(end, FFF_EOVERFLOW);
    if (neg)
      *p++ = '-';
    const char *s = fraction ? "nan" : "inf";
    for (int i = 0; i < 3; ++i)
      *p++ = s[i];
    return fff_written(p, 0);
  }
  if (exponent == 0 && fraction == 0)
    return fff_write_integer(p, end, 0, neg, 10, true, false);
  int e = (exponent ? (int)exponent : 1) - bias - f;
  uint64_t m = fraction + (exponent ? ((uint64_t)1 << f) : 0);
  fff_decimal_rep r = fff_shortest(m, e, !fraction && exponent > 1);
  int n = (int)fff_width(r.digits);
  int point = n + r.q;
  int power = point - 1;
  unsigned abs_power = (unsigned)(power < 0 ? -power : power);
  int sci = n + (n > 1) + 4 + (abs_power >= 100);
  int fixed = r.q >= 0 ? point : point > 0 ? n + 1 : 2 - r.q;
  bool scientific = sci < fixed;
  int length = scientific ? sci : fixed;
  if (end - p < length + (int)neg)
    return fff_written(end, FFF_EOVERFLOW);
  if (neg)
    *p++ = '-';
  if (scientific) {
    fff_decimal_chars(p + n + (n > 1), r.digits, (unsigned)n);
    if (n > 1) {
      p[0] = p[1];
      p[1] = '.';
    }
    p += n + (n > 1);
    *p++ = 'e';
    *p++ = power < 0 ? '-' : '+';
    if (abs_power >= 100)
      *p++ = (char)('0' + abs_power / 100);
    fff_write_two(p, abs_power % 100);
    p += 2;
  } else if (r.q >= 0) {
    // In fixed notation all digits up to the units place cost the
    // same space. Write the exact integer, even beyond UINT64_MAX.
    if (r.q > 0 && e > 0) {
      uint64_t low = (m % 100000000) << e;
      uint64_t high = ((m / 100000000) << e) + low / 100000000;
      if (high) {
        fff_decimal_chars(p + point - 8, high, (unsigned)(point - 8));
        fff_write_eight(p + point - 8, (unsigned)(low % 100000000));
      } else
        fff_decimal_chars(p + point, low, (unsigned)point);
    } else {
      fff_decimal_chars(p + n, r.digits, (unsigned)n);
      for (int i = n; i < point; ++i)
        p[i] = '0';
    }
    p += point;
  } else if (point <= 0) {
    *p++ = '0';
    *p++ = '.';
    for (int i = point; i < 0; ++i)
      *p++ = '0';
    p += n;
    fff_decimal_chars(p, r.digits, (unsigned)n);
  } else {
    fff_decimal_chars(p + n + 1, r.digits, (unsigned)n);
    for (int i = 0; i < point; ++i)
      p[i] = p[i + 1];
    p[point] = '.';
    p += n + 1;
  }
  return fff_written(p, 0);
}

#if FFF_LITTLE
#include "../tables/format_grid.inc"

// For a regular binary interval use P = 2^e / 10^(q+1) and B = 2^32
// or 2^64. Split m * ceil(P * B^2) into z + r/B, dropping the low limb.
// A coarse integer fits when r <= h or r >= B-h-1. Adding h+1 merges
// these into one unsigned comparison, and carry selects z+1. The generator
// certifies both endpoints for every significand, including even/odd ties.
// Otherwise the next finer grid is sufficient. Round 10*r/B to the nearest
// digit. The error in 10*m*P is below 10/B, so defer possible midpoints
// within 16/B to the exact interval writer unless P is an exact dyadic.
// For -bits <= e < 0, P = 2^(e-q-1) * 5^(-q-1) is exact in B.
// Adjacent fine residues are at least 2^(e-q) apart (>= 2^-22 for
// float, >= 2^-44 for double). A near midpoint is then an exact tie.
// Round u/2 to even by rounding u to a multiple of four.
FFF_FORCE FFF_INLINE uint64_t fff_grid_digits(uint64_t m, int e, bool single,
                                              unsigned expo, unsigned *tail,
                                              int *power) {
  // Integer approximations to floor(e * log10(2)), checked per exponent.
  int q = single ? (((e * 1233 + 46 * 4096) >> 12) - 46)
                 : (((e * 78913 + 324 * 262144) >> 18) - 324);
  bool near_half;
  unsigned close, u;
  uint64_t out;
  unsigned d;
  uint64_t z;
  if (single) {
    uint64_t t = fff_grid32[expo - 1];
    z = fff_high_product(m, t);
    unsigned r = (unsigned)((m * t) >> 32);
    unsigned h = (unsigned)(t >> 33) - (unsigned)(m & 1);
    unsigned shifted = r + h + 1;
    close = shifted <= 2 * h + 1;
    u = (unsigned)((uint64_t)r * 20 >> 32);
    z += shifted < r;
    near_half = ((unsigned)(r * 10 - 0x80000000u + 16) <= 32);
  } else {
    fff_multiplier t = fff_grid64[expo - 1];
    uint64_t a = fff_high_product(t.lo, m);
    uint64_t r = t.hi * m + a;
    z = fff_high_product(t.hi, m) + (r < a);
    uint64_t h = (uint64_t)(t.hi >> 1) - (m & 1);
    uint64_t shifted = r + h + 1;
    close = shifted <= 2 * h + 1;
    u = (unsigned)fff_high_product(r, 20);
    z += shifted < r;
    near_half = ((r * 10 - 0x8000000000000000ULL + 16) <= 32);
  }
  d = close ? 0 : (u + 1) / 2;
  if (FFF_WRITE_RARE(near_half && !close)) {
    if (e >= 0 || e < (single ? -32 : -64))
      return 0;
    d = ((u + 2) >> 2) * 2;
  }
  out = 10 * z + d;
  // The fine integer has 7..9 or 16..17 digits. Keep exactly 8 or
  // 16 for the vector writer and save an optional last digit separately.
  int extra = z >= (single ? 10000000 : 1000000000000000ULL);
  int small = single && z < 1000000;

  *tail = extra ? d : 0;
  *power = q + (single ? 7 : 15) - small + extra;
  if (single)
    out = small ? 10 * (unsigned)out : (unsigned)out;
  return extra ? z : out;
}
#endif
