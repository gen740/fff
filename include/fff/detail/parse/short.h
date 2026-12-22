// Try one complete decimal token. A miss leaves all prefix handling, including
// exponents and errors, to the ordinary parser.
FFF_FORCE FFF_INLINE bool fff_short_number(const char *p, const char *end,
                                           bool single, bool nearest,
                                           uint64_t *bits) {
  size_t n = (size_t)(end - p);
  if (!FFF_LITTLE || n - 1 >= 8 || !(nearest || fff_nearest()))
    return false;

  // Right-align overlapping words. For 1..3 bytes, the first, middle and
  // last loads cover the token. The shift discards any duplicated bytes.
  static const char zero[4] = {0};
  uint32_t a, b;
  FFF_COPY(&a, n >= 4 ? p : zero, 4);
  FFF_COPY(&b, n >= 4 ? end - 4 : zero, 4);
  uint32_t tiny = (uint8_t)p[0] | ((uint32_t)(uint8_t)p[n / 2] << 8) |
                  ((uint32_t)(uint8_t)end[-1] << 16);
  uint64_t head = n >= 4 ? a : tiny;
  unsigned shift = (unsigned)(8 - n) * 8;
  uint64_t x = (head << shift) | ((uint64_t)b << 32);
  bool neg = *p == '-';
  x ^= (neg ? 0x303030303030302dULL : 0x3030303030303030ULL) << shift;

  // XOR with '0' maps digits to 0..9 and '.' to 0x1e. A carry into
  // another lane can only come from an already invalid high-bit byte.
  uint64_t bad = ((x + 0x7676767676767676ULL) | x) & 0x8080808080808080ULL;
  uint64_t lanes = bad | (bad - (bad >> 7));
  if (((x ^ 0x1e1e1e1e1e1e1e1eULL) & lanes) || (bad & (bad - 1)) ||
      n <= (size_t)neg + (bad != 0))
    return false;

  // Move only the digits preceding the point. Without a point the mask is
  // zero and clz(0) == 64 gives a scale of one.
  uint64_t prefix = (bad << 1) - (bad != 0);
  x = (x & ~prefix) | ((x << 8) & prefix);
  unsigned frac = (fff_clz(bad) / 8) & 7;
  uint32_t m = (uint32_t)fff_integer_pack(x);
  // With a point there are at most seven digits. Both division operands
  // are exact even for binary32. Eight integer digits need only the cast.
  if (single) {
    float v = (float)m / (float)fff_decimal_powers[frac];
    *bits = fff_bits32(neg ? -v : v);
  } else {
    double v = (double)m / fff_decimal_powers[frac];
    *bits = fff_bits64(neg ? -v : v);
  }
  return true;
}
