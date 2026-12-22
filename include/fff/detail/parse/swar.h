FFF_INLINE int fff_stop(uint64_t l, uint64_t r) {
  return l ? fff_ctz(l) / 8 : 8 + fff_ctz(r) / 8;
}
// Two scalar words, little-endian byte lanes.
FFF_INLINE uint64_t fff_nondigits(uint64_t v) {
  const uint64_t top = 0x8080808080808080ULL;
  uint64_t low = v & ~top;
  return top &
         (v | (low + 0x4646464646464646ULL) | ~(low + 0x5050505050505050ULL));
}
FFF_INLINE uint64_t fff_swar_word(const char *p) {
  uint64_t v;
  FFF_COPY(&v, p, 8);
  return v;
}
FFF_INLINE uint64_t fff_swar_pack(uint64_t v) {
  // Three independent lane widths. Each step discards the unused half.
  v &= 0x0f0f0f0f0f0f0f0fULL;
  v = (v * 10 + (v >> 8)) & 0x00ff00ff00ff00ffULL;
  v = (v * 100 + (v >> 16)) & 0x0000ffff0000ffffULL;
  return (uint32_t)(v) * 10000 + (v >> 32);
}
FFF_INLINE fff_prefix fff_swar(const char *p, const char *end,
                               bool integer_only) {
  if (!FFF_LITTLE)
    return fff_empty_prefix();
  ptrdiff_t len = end - p;
  uint64_t a, b = 0;
  if (len >= 16) {
    a = fff_swar_word(p);
    b = fff_swar_word(p + 8);
  } else if (len >= 8) {
    a = fff_swar_word(p);
    if (len > 8)
      b = fff_swar_word(end - 8) >> ((16 - len) * 8);
  } else {
    uint32_t x, y;
    FFF_COPY(&x, p, 4);
    FFF_COPY(&y, end - 4, 4);
    a = x | ((uint64_t)(y) << ((len - 4) * 8));
  }
  bool neg = *p == '-';
  uint64_t left = fff_nondigits(a) & ~((uint64_t)(neg) << 7),
           right = fff_nondigits(b);
  int point = fff_stop(left, right);
  if (point <= neg)
    return fff_empty_prefix();
  int n = point;
  a &= ~((uint64_t)(neg) * 255);
  if (!integer_only && point < 16 && point < len && p[point] == '.') {
    if (point < 8) {
      left &= left - 1;
      uint64_t suffix = 0xffffffffffffff00ULL << (point * 8);
      a = (a & suffix) | ((a << 8) & ~suffix);
    } else {
      right &= right - 1;
      uint64_t suffix = 0xffffffffffffff00ULL << ((point - 8) * 8);
      b = (b & suffix) | ((b << 8) & ~suffix) | (a >> 56);
      a <<= 8;
    }
    n = fff_stop(left, right);
  }
  uint64_t m;
  if (n <= 8)
    m = fff_swar_pack(a << ((8 - n) * 8));
  else {
    int shift = (16 - n) * 8;
    m = fff_swar_pack(a << shift) * 100000000 +
        fff_swar_pack((b << shift) | (shift ? (a >> (64 - shift)) : 0));
  }
  fff_prefix result = {m, n, point};
  return result;
}
