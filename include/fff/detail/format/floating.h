#if FFF_LITTLE
// Place a decimal point in the packed digits. The caller handles
// the displaced final byte and any extra digit after this block.
FFF_FORCE FFF_INLINE void fff_insert_point(const uint64_t *words, int pos,
                                           uint64_t *lo, uint64_t *hi) {
  fff_digit_vector v = fff_point_vector(words, pos, 0);
  FFF_COPY(lo, &v, 8);
  FFF_COPY(hi, (const char *)&v + 8, 8);
}

FFF_FORCE FFF_INLINE char *fff_write_normal(char *first, uint64_t raw,
                                            bool single, bool overwrite) {
  int f = single ? 23 : 52, bias = single ? 127 : 1023;
  bool neg = (raw >> (single ? 31 : 63)) != 0;
  unsigned ex = (unsigned)(raw >> f) & (unsigned)(2 * bias + 1);
  uint64_t frac = raw & (((uint64_t)1 << f) - 1);
  int e = (int)ex - bias - f;
  uint64_t m = frac + ((uint64_t)1 << f);
  if (single && (unsigned)e < 7) {
    char *integer = fff_fixed_integer(first, (uint32_t)m << e, neg, overwrite);
    if (integer)
      return integer;
  }
  char *fixed = fff_fixed_block(first, m, e, neg, single, overwrite);
  if (fixed)
    return fixed;
  unsigned tail;
  int power;
  int width = single ? 8 : 16;
  uint64_t v;
  if (FFF_WRITE_RARE(ex - 1 >= (unsigned)(bias * 2) || !frac)) {
    if (ex)
      return NULL;
    if (!frac) {
      *first = '-';
      first[neg] = '0';
      return first + neg + 1;
    }
    // Subnormals have the same spacing as the smallest normal.
    // Restore the leading decimal digit to the expected position.
    v = fff_grid_digits(frac, 1 - bias - f, single, 1, &tail, &power);
    if (!v)
      return NULL;
    int missing = width - (int)fff_width(v);
    power -= missing;
    v *= fff_places[missing];
  } else {
    v = fff_grid_digits(m, e, single, ex, &tail, &power);
    if (FFF_WRITE_RARE(!v))
      return NULL;
  }
  int point = power + 1;
  uint64_t words[2];
  int n = fff_digit_block(words, v, single);
  n = tail ? width + 1 : n;
  *first = '-';
  char *p = first + neg;

  // Fixed wins a length tie. Scientific notation needs a point for
  // n > 1 and at least four characters for its exponent. A third
  // exponent digit is possible only when scientific already wins.
  int t = n > 1;
  bool sci = (unsigned)(power + 3 + t) > (unsigned)(n + 6 + 2 * t);
  if (sci) {
    int len = n + t;
    uint64_t exp = fff_exponents[324 + power];
    uint64_t lo, hi;
    fff_insert_point(words, 1, &lo, &hi);
    uint64_t end = (words[1] >> 56) | ((uint64_t)('0' + tail) << 8);
    if (overwrite) {
      FFF_COPY(p, &lo, 8);
      if (!single)
        FFF_COPY(p + 8, &hi, 8);
      FFF_COPY(p + width, &end, 2);
      FFF_COPY(p + len, &exp, 8);
    } else {
      // All exponents occupy at least four bytes. Clamp each
      // four-byte store to their start, then replace the overlap.
      FFF_COPY(p, &lo, 4);
      FFF_COPY(p + (len < 4 ? len : 4), (char *)&lo + 4, 4);
      if (!single) {
        FFF_COPY(p + (len < 8 ? len : 8), &hi, 4);
        FFF_COPY(p + (len < 12 ? len : 12), (char *)&hi + 4, 4);
      }
      FFF_COPY(p + (len < width ? len : width), &end, 2);
      FFF_COPY(p + len, &exp, 4);
      if (!single) {
        // A second overlapping store covers both e+99 and e+100.
        unsigned diff = (exp >> 56) - 4;
        uint32_t high = exp >> (8 * diff);
        FFF_COPY(p + len + diff, &high, 4);
      }
    }
    return p + len + (single ? 4 : exp >> 56);
  }
  // For e > 0 a fixed result must contain the exact integer.
  // A point at or before zero needs a leading "0." and zero padding.
  int pos = point;
  if (FFF_WRITE_RARE((unsigned)(pos - 1) >= (e > 0 ? 1u : (unsigned)width))) {
    if (e < -f) {
      if (overwrite) {
        // Fixed notation puts at most three zeros after the point.
        FFF_COPY(p, "0.000000", 8);
        p += 2 - point;
        fff_copy_digits(p, words, single);
        p[width] = (char)('0' + tail);
        return p + n;
      }
      *p++ = '0';
      *p++ = '.';
      if (point < 0)
        *p++ = '0';
      if (point < -1)
        *p++ = '0';
      if (point < -2)
        *p++ = '0';
      if (n == 16)
        FFF_COPY(p, words, 16);
      else if (n > width) {
        fff_copy_digits(p, words, single);
        p[width] = (char)('0' + tail);
      } else
        fff_part(p, words[0], words[1], n);
      return p + n;
    }
    if (!single)
      return fff_exact_large(p, m, e, point);
    uint64_t block[2];
    fff_digit_block(block, m << e, false);
    const char *buf = (const char *)block;
    FFF_COPY(p, buf + (16 - point), 8);
    FFF_COPY(p + point - 8, buf + 8, 8);
    return p + point;
  }
  int len = n > pos ? n + 1 : pos;

  uint64_t end =
      (pos == width ? '.' : words[1] >> 56) | ((uint64_t)('0' + tail) << 8);
  uint64_t lo, hi;
  fff_insert_point(words, pos, &lo, &hi);
  if (!overwrite && len < width) {
    fff_part(p, lo, hi, len);
  } else {
    FFF_COPY(p, &lo, 8);
    if (!single)
      FFF_COPY(p + 8, &hi, 8);
    if (overwrite || len > width)
      p[width] = (char)end;
    if (overwrite || len > width + 1)
      p[width + 1] = (char)(end >> 8);
  }
  return p + len;
}
#endif

FFF_FORCE FFF_CX fff_to_result fff_write_float(char *first, char *end,
                                               uint64_t raw, bool single,
                                               bool overwrite) {
  (void)overwrite;
#if FFF_LITTLE
  // The longest possible outputs fit, so no check is needed between
  // computing the last significant digit and committing the stores.
  if (!FFF_CONSTANT() && end - first >= (single ? 19 : 27)) {
    char *p = fff_write_normal(first, raw, single, overwrite);
    if (p)
      return fff_written(p, 0);
  }
#endif
  return fff_write_float_exact(first, end, raw, single);
}
