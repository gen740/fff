// At least 16 bytes have been consumed. For zero to three remaining
// bytes the overlapping word is shifted in 64 bits, including a shift by 32.
FFF_INLINE fff_fragment fff_integer_tail(const char *p, const char *end) {
  uint32_t w;
  if (end - p >= 4)
    FFF_COPY(&w, p, 4);
  else {
    FFF_COPY(&w, end - 4, 4);
    w = (uint32_t)((uint64_t)w >> ((4 - (end - p)) * 8));
  }
  return fff_unpack(w);
}

FFF_TEMPLATE
FFF_FORCE FFF_CX FFF_RESULT fff_integer(const FFF_CHAR *first,
                                        const FFF_CHAR *end, uint64_t max_value,
                                        bool is_signed, int base, unsigned f) {
  first = fff_spaces(first, end, f);

  if (first == end || base < 2 || base > 36)
    FFF_RETURN(first, FFF_EINVAL, 0);
  bool neg = is_signed && *first == '-';
  const FFF_CHAR *start =
      first + (neg || (*first == '+' && fff_has(f, FFF_ALLOW_LEADING_PLUS)));
  const FFF_CHAR *p = start;
  uint64_t limit = max_value + neg;
  uint64_t m = 0;
  bool overflow = false;
  if (base == 10) {
#if defined(FFF_INT_AVX2) || defined(FFF_INT_SWAR)
    FFF_IF(FFF_NARROW) {
#ifdef FFF_INT_AVX2
      if (!FFF_CONSTANT()) {
#else
      if (!FFF_CONSTANT() && end - first >= 4) {
#endif
        bool sign = start != first;
#ifdef FFF_INT_AVX2
#ifdef __clang__
        if (is_signed && max_value == INT64_MAX)
          return fff_x86_i64(first, end, neg, sign, false);
#endif
        if (!is_signed && max_value == UINT64_MAX && !sign)
          return fff_x86_i64(first, end, false, false, true);
        bool short_u32 = false;
#if defined(__GNUC__) && !defined(__clang__)
        short_u32 = max_value == UINT32_MAX;
#endif
        fff_prefix a = fff_x86_integer_head(first, end, sign, short_u32);
#else
        bool use_neon = is_signed && max_value == INT64_MAX;
        fff_prefix a = fff_integer_head(first, end, sign, use_neon);
#endif
        p = first + a.n;
        m = a.m;
        if (a.n <= sign)
          FFF_RETURN(first, FFF_EINVAL, 0);
        // With AVX2 the length check is independent of the SIMD stop mask.
        bool done = a.n < 16;
#ifdef FFF_INT_AVX2
        if (max_value > UINT32_MAX)
          done = end - first <= 16;
#endif
        if (done) {
          if (max_value < 9999999999999999ULL && m > limit)
            FFF_RETURN(p, FFF_ERANGE, 0);
          FFF_RETURN(p, 0, neg ? 0 - m : m);
        }
        // For narrower targets test the 16-byte prefix immediately. The
        // checked loop below handles the rare continuation after leading zeros.
        if (max_value > UINT32_MAX) {
#ifdef FFF_INT_AVX2
          // The load address depends only on the available length. If a
          // delimiter ended the prefix, ignore all bytes from this window.
          unsigned len = end - first < 20 ? (unsigned)(end - first) : 20;
          uint32_t w;
          FFF_COPY(&w, first + (len - 4), 4);
          w = (uint32_t)((uint64_t)w >> (8 * (20 - len)));
          fff_fragment frag = fff_unpack(a.n == 16 ? w : 0);
#else
          fff_fragment frag = fff_integer_tail(p, end);
#endif
          // Twenty characters overflow any signed type if the first is a
          // nonzero digit. A sign or zero leaves at most 19 digits, which
          // fit the unsigned accumulator. Check the target limit below.
          if (is_signed)
            overflow = (frag.count == 4) & (*first > '0');
          else
            overflow =
                frag.count == 4 &&
                (m > UINT64_MAX / 10000 ||
                 (m == UINT64_MAX / 10000 && frag.part > UINT64_MAX % 10000));
          m = m * fff_ten[frag.count] + frag.part;
          p += frag.count;
#ifdef FFF_INT_AVX2
          if (end - first <= 20 || frag.count < 4 || !fff_digit(*p)) {
#else
          if (p == end || !fff_digit(*p)) {
#endif
            if (overflow || m > limit)
              FFF_RETURN(p, FFF_ERANGE, 0);
            FFF_RETURN(p, 0, neg ? 0 - m : m);
          }
        }
      }
    }
#else
    if (start == end || !fff_digit(*start))
      FFF_RETURN(first, FFF_EINVAL, 0);
    fff_prefix a = fff_initial(start, end, false, NULL);
    p += a.n;
    m = a.m;
    if (a.n && a.n < 16) {
      if (m > limit)
        FFF_RETURN(p, FFF_ERANGE, 0);
      FFF_RETURN(p, 0, neg ? 0 - m : m);
    }
    FFF_IF(FFF_NARROW && FFF_LITTLE) {
      if (a.n == 16 && p != end) {
        fff_fragment frag = fff_integer_tail(p, end);
        uint32_t part = frag.part, count = frag.count;
        overflow = count == 4 &&
                   (m > UINT64_MAX / 10000 ||
                    (m == UINT64_MAX / 10000 && part > UINT64_MAX % 10000));
        m = m * fff_ten[count] + part;
        p += count;
      }
    }
#endif
    if (overflow || m > limit)
      FFF_RETURN(fff_skip_digits(p, end), FFF_ERANGE, 0);
    while (p != end && fff_digit(*p)) {
      unsigned d = *p++ - '0';
      if (m > limit / 10 || (m == limit / 10 && d > limit % 10))
        FFF_RETURN(fff_skip_digits(p, end), FFF_ERANGE, 0);
      m = m * 10 + d;
    }
  } else {
    uint64_t bound = limit / base, rest = limit % base;
    while (p != end) {
      uint32_t c = (uint32_t)(*p);
      unsigned d = fff_digit(*p)
                       ? c - '0'
                       : ((c | 32) - 'a' < 26 ? (c | 32) - 'a' + 10 : 36);
      if (d >= (unsigned)(base))
        break;
      overflow |= m > bound || (m == bound && d > rest);
      m = m * base + d;
      ++p;
    }
  }
  if (p == start)
    FFF_RETURN(first, FFF_EINVAL, 0);
  if (overflow || m > limit)
    FFF_RETURN(p, FFF_ERANGE, 0);
  FFF_RETURN(p, 0, neg ? 0 - m : m);
}
