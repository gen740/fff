FFF_TEMPLATE
FFF_FORCE FFF_CX FFF_RESULT fff_floating(const FFF_CHAR *first,
                                         const FFF_CHAR *end, bool single,
                                         unsigned f, FFF_CHAR dot,
                                         unsigned hints) {
  first = fff_spaces(first, end, f);
  if (first == end)
    FFF_RETURN(first, EINVAL, 0);
  if (fff_has(f, FFF_HEX))
    return fff_hex(first, end, single, f, dot);
  bool nearest = fff_has(hints, FFF_ASSUME_NEAREST);
  bool random_sign = fff_has(hints, FFF_UNPREDICTABLE_SIGN);
  bool neg = *first == '-';
  const FFF_CHAR *start =
      first +
      (random_sign
           ? (neg | ((*first == '+') & fff_has(f, FFF_ALLOW_LEADING_PLUS)))
           : (neg || (*first == '+' && fff_has(f, FFF_ALLOW_LEADING_PLUS))));
  bool json = fff_has(f, 32), fort = fff_has(f, 64);
  fff_prefix h = fff_empty_prefix();
  if (f == FFF_GENERAL && dot == '.') {
    h = fff_initial(first, end, false, single);
  }

  if (!single) {
    if ((unsigned)(h.n - 1) < 15 &&
        (first + h.n == end || (first[h.n] | 32) != 'e') &&
        (nearest || fff_nearest())) {
      int frac = h.n - h.point - (h.n != h.point);
      double x = (double)((int64_t)(h.m)) / fff_decimal_powers[frac];
      if (random_sign)
        FFF_RETURN(first + h.n, 0, fff_bits64(x) | ((uint64_t)neg << 63));
      double v = neg ? -x : x;
      FFF_RETURN(first + h.n, 0, fff_bits64(v));
    }
  }
  const FFF_CHAR *p = h.n ? first + h.n : start;
  uint64_t m = h.m;
  const FFF_CHAR *point = h.point < h.n ? first + h.point : NULL;
  int64_t discarded = 0;
  bool more = !h.n || h.n == 16;
  FFF_IF(FFF_NARROW && FFF_LITTLE) {
    if (h.n == 16 && point && end - p >= 4) {
#ifdef FFF_APPLE_NEON
      uint64_t tail_word;
      if (end - p >= 8)
        memcpy(&tail_word, p, 8);
      else {
        memcpy(&tail_word, end - 8, 8);
        tail_word >>= (8 - (end - p)) * 8;
      }
      fff_fragment frag = fff_unpack((uint32_t)(tail_word));
      uint32_t part = frag.part, count = frag.count;
#else
      fff_fragment frag = fff_four(p);
      uint32_t part = frag.part, count = frag.count;
#endif
      m = m * fff_ten[count] + part;
      p += count;
      more = count == 4;
#ifdef FFF_APPLE_NEON
      uint64_t suffix = tail_word >> (count * 8);
      // Resolve 2-3 digit signed scientific exponents from the already
      // loaded tail. Verify the next character for partial conversions.
      if (count <= 3 && (suffix & 0xff) == 101 &&
          ((suffix >> 8 & 255) == 43 || (suffix >> 8 & 255) == 45)) {
        uint32_t x = (uint32_t)(suffix >> 16) - 0x303030u;
        if ((x & 255) < 10 && ((x >> 8) & 255) < 10) {
          int v = (x & 255) * 10 + ((x >> 8) & 255);
          bool third = ((x >> 16) & 255) < 10;
          if (third)
            v = 10 * v + ((x >> 16) & 255);
          const FFF_CHAR *next = p + 4 + third;
          if (next == end || !fff_digit(*next)) {
            int q = ((suffix >> 8 & 255) == 45 ? -v : v) - (int)(p - point - 1);
            return fff_binary(start, p, next, dot, m, q, false, neg, single);
          }
        }
      }
#endif
    }
  }
  if (more) {
    for (;;) {
      while (p != end && fff_digit(*p) && m < 1000000000000000000ULL)
        m = m * 10 + (*p++ - '0');
      if (p != end && fff_digit(*p)) {
        const FFF_CHAR *t = fff_skip_digits(p, end);
        discarded += t - p;
        p = t;
      }
      if (point || p == end || *p != dot)
        break;
      point = p++;
    }
  }
  if (!h.n && (p == start || (point == start && p == start + 1)))
    return fff_special(first, start, end, single, neg, f);
  if (json && (*first == '+' || point == start || (point && point + 1 == p) ||
               (*start == '0' && (point ? point : p) - start > 1)))
    FFF_RETURN(first, EINVAL, 0);
  if (fff_has(f, FFF_JS_RULE) && *start == '0' &&
      (point ? point : p) - start > 1) {
    const FFF_CHAR *last = point ? point : p;
    const FFF_CHAR *k = start + 1;
    if (fff_has(f, FFF_JS_SLOPPY_RULE))
      while (k != last && *k < '8')
        ++k;
    if (!fff_has(f, FFF_JS_SLOPPY_RULE) || k == last)
      FFF_RETURN(first, EINVAL, 0);
  }
  const FFF_CHAR *digits_end = p;
  int64_t q = discarded - (point ? p - point - 1 : 0);
  if (p != end &&
      ((fff_has(f, FFF_SCIENTIFIC) && (*p == 'e' || *p == 'E')) ||
       (fort && (*p == 'd' || *p == 'D' || *p == '+' || *p == '-'))))
    q += fff_exponent(&p, end);
  if (fff_has(f, FFF_SCIENTIFIC) && !fff_has(f, FFF_FIXED) && p == digits_end)
    FFF_RETURN(first, EINVAL, 0);
  if (!FFF_CONSTANT() && !discarded &&
      (((uint64_t)(-q) <= (uint64_t)(single ? 10 : 22)) &
       (m <= ((uint64_t)(1) << (single ? 24 : 53)))) &&
      (nearest || fff_nearest())) {
    if (single) {
      float x = (float)(int64_t)m / (float)fff_decimal_powers[-q];
      if (random_sign)
        FFF_RETURN(p, 0, fff_bits32(x) | ((uint32_t)neg << 31));
      FFF_RETURN(p, 0, fff_bits32(neg ? -x : x));
    }
    double x = (double)(int64_t)m / fff_decimal_powers[-q];
    if (random_sign)
      FFF_RETURN(p, 0, fff_bits64(x) | ((uint64_t)neg << 63));
    FFF_RETURN(p, 0, fff_bits64(neg ? -x : x));
  }
  return fff_binary(start, digits_end, p, dot, m, q, discarded != 0, neg,
                    single);
}
