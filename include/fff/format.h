// Shared bounded C11 / C++20 writers. No terminator, allocation or locale.
FFF_DATA char fff_pairs[] = "0001020304050607080910111213141516171819"
                            "2021222324252627282930313233343536373839"
                            "4041424344454647484950515253545556575859"
                            "6061626364656667686970717273747576777879"
                            "8081828384858687888990919293949596979899";

FFF_DATA uint64_t fff_places[] = {1,
                                  10,
                                  100,
                                  1000,
                                  10000,
                                  100000,
                                  1000000,
                                  10000000,
                                  100000000,
                                  1000000000,
                                  10000000000ULL,
                                  100000000000ULL,
                                  1000000000000ULL,
                                  10000000000000ULL,
                                  100000000000000ULL,
                                  1000000000000000ULL,
                                  10000000000000000ULL,
                                  100000000000000000ULL,
                                  1000000000000000000ULL,
                                  10000000000000000000ULL};

FFF_CX unsigned fff_width(uint64_t x) {
  unsigned top = (unsigned)(63 - fff_clz(x | 1));
  unsigned k = (top * 1233) >> 12;
  return k + 1 + (x >= fff_places[k + 1]);
}
FFF_CX void fff_write_two(char *p, unsigned x) {
  p[0] = fff_pairs[2 * x];
  p[1] = fff_pairs[2 * x + 1];
}
FFF_CX void fff_write_four(char *p, unsigned v) {
  fff_write_two(p, v / 100);
  fff_write_two(p + 2, v % 100);
}
FFF_CX void fff_write_eight(char *p, unsigned v) {
  fff_write_four(p, v / 10000);
  fff_write_four(p + 4, v % 10000);
}
FFF_CX void fff_decimal_chars(char *end, uint64_t x, unsigned n) {
  if (n > 8) {
    end -= 8;
    fff_write_eight(end, (unsigned)(x % 100000000));
    x /= 100000000;
    n -= 8;
    if (n > 8) {
      end -= 8;
      fff_write_eight(end, (unsigned)(x % 100000000));
      x /= 100000000;
      n -= 8;
    }
  }
  unsigned v = (unsigned)x;
  if (n > 4) {
    end -= 4;
    fff_write_four(end, v % 10000);
    v /= 10000;
    n -= 4;
  }
  if (n > 2) {
    end -= 2;
    fff_write_two(end, v % 100);
    v /= 100;
    n -= 2;
  }
  if (n == 1)
    end[-1] = (char)('0' + v);
  else
    fff_write_two(end - 2, v);
}
FFF_CX fff_to_result fff_written(char *p, int ec) {
  fff_to_result r = {p, ec};
  return r;
}
FFF_CX fff_to_result fff_write_integer(char *p, char *end, uint64_t m, bool neg,
                                       int base) {
  if (base == 10) {
    unsigned n = fff_width(m);
    if ((size_t)(end - p) < n + neg)
      return fff_written(end, EOVERFLOW);
    // At least one digit fits. A positive number overwrites the sign.
    *p = '-';
    p += neg;
    if (FFF_CONSTANT()) {
      fff_decimal_chars(p + n, m, n);
      return fff_written(p + n, 0);
    }
    // Reduce the low and high blocks independently. The two ends of
    // each copy may overlap, but all writes stay inside the digit span.
    char buf[20];
    fff_write_eight(buf + 12, (unsigned)(m % 100000000));
    if (n > 8) {
      uint64_t hi = m / 100000000;
      fff_write_eight(buf + 4, (unsigned)(hi % 100000000));
      fff_write_four(buf, (unsigned)(hi / 100000000));
    }
    const char *src = buf + 20 - n;
    if (n >= 8) {
      memcpy(p, src, 8);
      if (n > 16)
        memcpy(p + 8, src + 8, 4);
      memcpy(p + n - 8, buf + 12, 8);
    } else if (n >= 4) {
      memcpy(p, src, 4);
      memcpy(p + n - 4, buf + 16, 4);
    } else {
      p[0] = src[0];
      p[n / 2] = src[n / 2];
      p[n - 1] = buf[19];
    }
    return fff_written(p + n, 0);
  }
  if (base < 2 || base > 36)
    return fff_written(p, EINVAL);
  char tmp[64];
  unsigned n = 0;
  do {
    unsigned v = (unsigned)(m % (unsigned)base);
    tmp[n++] = (char)(v < 10 ? '0' + v : 'a' + v - 10);
    m /= (unsigned)base;
  } while (m);
  if ((size_t)(end - p) < n + neg)
    return fff_written(end, EOVERFLOW);
  if (neg)
    *p++ = '-';
  while (n)
    *p++ = tmp[--n];
  return fff_written(p, 0);
}

typedef struct {
  uint64_t hi, lo;
} fff_multiplier;
FFF_DATA fff_multiplier fff_write_factors[] = {
#include "format_powers.inc"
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

FFF_CX fff_to_result fff_write_float(char *p, char *end, uint64_t raw,
                                     bool single) {
  int f = single ? 23 : 52;
  int bias = single ? 127 : 1023;
  bool neg = (raw >> (single ? 31 : 63)) != 0;
  unsigned exponent = (unsigned)(raw >> f) & (unsigned)(2 * bias + 1);
  uint64_t fraction = raw & (((uint64_t)1 << f) - 1);
  if (exponent == (unsigned)(2 * bias + 1)) {
    if (end - p < 3 + (int)neg)
      return fff_written(end, EOVERFLOW);
    if (neg)
      *p++ = '-';
    const char *s = fraction ? "nan" : "inf";
    for (int i = 0; i < 3; ++i)
      *p++ = s[i];
    return fff_written(p, 0);
  }
  if (exponent == 0 && fraction == 0)
    return fff_write_integer(p, end, 0, neg, 10);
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
    return fff_written(end, EOVERFLOW);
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
