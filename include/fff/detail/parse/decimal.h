FFF_TEMPLATE
FFF_FORCE FFF_CX FFF_RESULT fff_floating(const FFF_CHAR *first,
                                         const FFF_CHAR *end, bool single,
                                         unsigned f, FFF_CHAR dot,
                                         unsigned hints) {
  first = fff_spaces(first, end, f);
  if (first == end)
    FFF_RETURN(first, FFF_EINVAL, 0);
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
#ifdef FFF_NO_STD
  // Clang can fold the empty prefix into a call to memset at -O0.
  fff_prefix h;
  h.m = 0;
  h.n = h.point = 0;
#else
  fff_prefix h = fff_empty_prefix();
#endif
  bool exponent = false;
  bool general = f == FFF_GENERAL && dot == '.';
  if (general)
    h = fff_initial(first, end, single, &exponent);

#if defined(FFF_APPLE_NEON) || defined(FFF_INTEL_CLANG_AVX2)
  bool direct = ((unsigned)(h.n - 1) < (single ? 13u : 15u)) & !exponent;
#else
  bool direct = !single && (unsigned)(h.n - 1) < 15 &&
                (first + h.n == end || (first[h.n] | 32) != 'e');
#endif
  if (direct && (nearest || fff_nearest())) {
    int frac = h.n - h.point - (h.n != h.point);
    double x = (double)(int64_t)h.m / fff_decimal_powers[frac];
#if defined(FFF_APPLE_NEON) || defined(FFF_INTEL_CLANG_AVX2)
    // A leading digit and the point leave at most 11 fractional digits.
    // In units of half a float ulp, the reduced denominator is at most
    // max(5^11, m/2^24) < 2^26. A non-tie therefore cannot round onto a
    // midpoint in binary64 (error <= 2^-29). Exact ties stay exact.
    if (single)
      FFF_RETURN(first + h.n, 0, fff_bits32((float)x) | ((uint32_t)neg << 31));
#endif
#ifdef FFF_INTEL_CLANG_AVX2
    FFF_RETURN(first + h.n, 0, fff_bits64(x) | ((uint64_t)neg << 63));
#else
    if (random_sign)
      FFF_RETURN(first + h.n, 0, fff_bits64(x) | ((uint64_t)neg << 63));
    FFF_RETURN(first + h.n, 0, fff_bits64(neg ? -x : x));
#endif
  }
#if defined(FFF_APPLE_NEON) || defined(FFF_INTEL_CLANG_AVX2)
  FFF_IF(FFF_NARROW) {
#ifdef FFF_APPLE_NEON
    // A stop inside the window completes the significand. The
    // exponent marker, if present, is already known from that load.
    if ((unsigned)(h.n - 1) < 15) {
      const FFF_CHAR *stop = first + h.n;
      const FFF_CHAR *next = stop;
      int64_t q = h.point - h.n + (h.point < h.n);
      if (exponent)
        q += fff_decimal_exponent(&next, end, true);
      return fff_binary(start, stop, next, dot, h.m, q, false, neg, single);
    }
#endif
    // A full prefix with one point holds at most 15 digits. Test the
    // remaining bytes from the end, independently of the stop position.
    size_t length = (size_t)(end - first);
#ifdef FFF_APPLE_NEON
    bool complete = length - 16 <= 4 && h.n == 16 && h.point < 16;
#else
    bool complete = (h.n == 16) & (h.point < 16) & (length <= 20);
#endif
    if (complete) {
      unsigned n = (unsigned)length - 16;
      uint32_t w;
      FFF_COPY(&w, end - 4, 4);
      // The load overlaps validated input. Pad on the left with ASCII zeros.
      uint32_t mask = (uint32_t)(0xffffffffULL << (32 - 8 * n));
      uint32_t x = (w & mask) | (0x30303030u & ~mask);
      if (fff_four_digits(x)) {
        unsigned part = fff_reduce_four(x & 0x0f0f0f0fu);
        uint64_t m = h.m * fff_ten[n] + part;
        // At most 19 digits, with -18 <= q <= 0. Only zero can
        // fall outside the normal range of either format.
        int q = h.point - 15 - (int)n;
        return fff_binary_core(start, end, end, dot, m, q, false, neg, single,
                               true);
      }
    }
  }
#endif
  const FFF_CHAR *p = h.n ? first + h.n : start;
  uint64_t m = h.m;
  const FFF_CHAR *point = h.point < h.n ? first + h.point : NULL;
  int64_t discarded = 0;
  bool more = !h.n || h.n == 16;
  FFF_IF(FFF_NARROW && FFF_LITTLE) {
    if (h.n == 16 && point && end - p >= 4) {
      fff_fragment frag = fff_four(p);
      m = m * fff_ten[frag.count] + frag.part;
      p += frag.count;
      more = frag.count == 4;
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
    FFF_RETURN(first, FFF_EINVAL, 0);
  if (fff_has(f, FFF_JS_RULE) && *start == '0' &&
      (point ? point : p) - start > 1) {
    const FFF_CHAR *last = point ? point : p;
    const FFF_CHAR *k = start + 1;
    if (fff_has(f, FFF_JS_SLOPPY_RULE))
      while (k != last && *k < '8')
        ++k;
    if (!fff_has(f, FFF_JS_SLOPPY_RULE) || k == last)
      FFF_RETURN(first, FFF_EINVAL, 0);
  }
  const FFF_CHAR *digits_end = p;
  int64_t q = discarded - (point ? p - point - 1 : 0);
  if (p != end &&
      ((fff_has(f, FFF_SCIENTIFIC) && (*p == 'e' || *p == 'E')) ||
       (fort && (*p == 'd' || *p == 'D' || *p == '+' || *p == '-'))))
    q += fff_decimal_exponent(&p, end, !fort);
  if (fff_has(f, FFF_SCIENTIFIC) && !fff_has(f, FFF_FIXED) && p == digits_end)
    FFF_RETURN(first, FFF_EINVAL, 0);
  // For general decimals, send the rest straight to the integer converter.
  // Avoid another rounding-mode check and branch on the remaining inputs.
#if defined(FFF_APPLE_NEON) || defined(FFF_INTEL_CLANG_AVX2)
  bool try_division = !general || !FFF_NARROW;
#else
  bool try_division = true;
#endif
  if (try_division && !FFF_CONSTANT() && !discarded &&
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
