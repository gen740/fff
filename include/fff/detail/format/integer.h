#if FFF_LITTLE
// Split by 10^8, write the leading fragment, then overwrite any
// overlap with the complete low blocks. Overwrite mode has room for
// 10 or 20 magnitude bytes even when the result is just one digit.
FFF_FORCE FFF_INLINE char *fff_u32_digits(char *p, uint32_t x, bool neg,
                                          bool overwrite) {
  unsigned n = fff_width(x);
  unsigned hi = x / 100000000;
  uint64_t w[2];
  fff_digit_block(w, x - hi * 100000000, true);
  *p = '-';
  p += neg;
  uint16_t two;
  FFF_COPY(&two, fff_pairs + hi * 2 + (n == 9), 2);
  if (overwrite) {
    unsigned prefix = n > 8 ? n - 8 : 0;
    uint64_t low = w[0] >> ((8 + prefix - n) * 8);
    FFF_COPY(p, &two, 2);
    FFF_COPY(p + prefix, &low, 8);
    return p + n;
  }
  uint64_t first = n <= 8 ? w[0] >> ((8 - n) * 8) : two;
  uint64_t unused;
  char *discard = (char *)&unused;
  fff_tiny(p, first, n);
  FFF_COPY(fff_slot(p + (n & 7), discard, n, 8), w, 8);
  return p + n;
}
FFF_FORCE FFF_INLINE char *fff_u64_digits(char *p, uint64_t m, bool neg,
                                          bool overwrite) {
  uint64_t upper = m / 100000000;
  unsigned v = (unsigned)(m - upper * 100000000);
  unsigned h = (unsigned)(upper / 100000000);
  unsigned u = (unsigned)upper - h * 100000000;
  unsigned n = fff_width(m);
  uint64_t a = fff_eightq(v) | 0x3030303030303030ULL;
  uint64_t b = fff_eightq(u) | 0x3030303030303030ULL;
  uint64_t c = (uint64_t)(fff_quad[h] | 0x30303030u) << 32;
  uint64_t first = (n > 16 ? c : n > 8 ? b : a) >> (((0u - n) & 7) * 8);
  uint64_t middle = n >= 16 ? b : a;
  *p = '-';
  p += neg;
  if (overwrite) {
    // For one or two blocks, the last store covers the unused middle.
    unsigned lead = ((n - 1) & 7) + 1;
    FFF_COPY(p, &first, 8);
    FFF_COPY(p + lead, &b, 8);
    FFF_COPY(p + (n > 16 ? n - 8 : lead), &a, 8);
    return p + n;
  }
  fff_tiny(p, first, n);
  uint64_t discard;
  FFF_COPY(fff_slot(p + (n & 7), (char *)&discard, n, 8), &middle, 8);
  FFF_COPY(fff_slot(p + (n & 7) + 8, (char *)&discard, n, 16), &a, 8);
  return p + n;
}
#endif

FFF_FORCE FFF_CX fff_to_result fff_write_integer(char *p, char *end, uint64_t m,
                                                 bool neg, int base, bool small,
                                                 bool overwrite) {
  (void)small;
  (void)overwrite;
  if (base == 10) {
#if FFF_LITTLE
    if (!FFF_CONSTANT() && end - p >= (small ? 10 : 20) + (int)neg)
      return fff_written(small ? fff_u32_digits(p, (uint32_t)m, neg, overwrite)
                               : fff_u64_digits(p, m, neg, overwrite),
                         0);
#endif
    unsigned n = fff_width(m);
    if ((size_t)(end - p) < n + neg)
      return fff_written(end, FFF_EOVERFLOW);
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
      FFF_COPY(p, src, 8);
      if (n > 16)
        FFF_COPY(p + 8, src + 8, 4);
      FFF_COPY(p + n - 8, buf + 12, 8);
    } else if (n >= 4) {
      FFF_COPY(p, src, 4);
      FFF_COPY(p + n - 4, buf + 16, 4);
    } else {
      p[0] = src[0];
      p[n / 2] = src[n / 2];
      p[n - 1] = buf[19];
    }
    return fff_written(p + n, 0);
  }
  if (base < 2 || base > 36)
    return fff_written(p, FFF_EINVAL);
  char tmp[64];
  unsigned n = 0;
  do {
    unsigned v = (unsigned)(m % (unsigned)base);
    tmp[n++] = (char)(v < 10 ? '0' + v : 'a' + v - 10);
    m /= (unsigned)base;
  } while (m);
  if ((size_t)(end - p) < n + neg)
    return fff_written(end, FFF_EOVERFLOW);
  if (neg)
    *p++ = '-';
  while (n)
    *p++ = tmp[--n];
  return fff_written(p, 0);
}
