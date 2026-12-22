// Shared prefix, digit, special-value and exponent scanners.

FFF_DATA double fff_decimal_powers[] = {
    1,    10,   100,  1000, 1e4,  1e5,  1e6,  1e7,  1e8,  1e9,  1e10, 1e11,
    1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
FFF_INLINE bool fff_nearest(void) {
#if defined(FFF_PURE_C) || defined(FFF_DISABLE_SIMD)
  return false;
#elif defined(__wasm__)
  return true;
#elif defined(__aarch64__) && defined(__GNUC__)
#if defined(__clang__)
  uint64_t fp = __builtin_arm_rsr64("fpcr");
#else
  uint64_t fp = __builtin_aarch64_get_fpcr();
#endif
  return !(fp & 0xc00000);
#elif defined(__SSE2__)
  return (_mm_getcsr() & 0x6000) == 0;
#else
  return false;
#endif
}
FFF_TEMPLATE
FFF_CX const FFF_CHAR *fff_spaces(const FFF_CHAR *p, const FFF_CHAR *end,
                                  unsigned f) {
  if (fff_has(f, FFF_SKIP_WHITE_SPACE))
    while (p != end && (*p == ' ' || (*p >= 9 && *p <= 13)))
      ++p;
  return p;
}
// Integer callers pass NULL. The tuned decimal scanners also report an
// exponent marker at the first stop inside the 16-byte window.
FFF_TEMPLATE
FFF_FORCE FFF_CX fff_prefix fff_initial(const FFF_CHAR *p, const FFF_CHAR *end,
                                        bool single, bool *exponent) {
  const bool integer_only = !exponent;
  (void)single;
  (void)integer_only;
  FFF_IF(FFF_NARROW) {
#if defined(FFF_APPLE_NEON) || defined(FFF_INTEL_CLANG_AVX2)
    // Decimal callers have already checked that the span is nonempty.
    bool enough = !integer_only || end - p >= 4;
#else
    bool enough = end - p >= 4;
#endif
    if (!FFF_CONSTANT() && enough) {
#if defined(FFF_SWAR) && !defined(FFF_DISABLE_SIMD)
      return fff_swar(p, end, integer_only);
#elif defined(FFF_HAS_VECTOR)
#ifdef FFF_APPLE_NEON
      if (integer_only)
        return fff_swar(p, end, true);
#endif
#ifdef FFF_WASM_SWAR_FLOAT
      // On Wasmtime, choosing once by type avoids a length branch on
      // mixed inputs. Keep SIMD for double and the long digit scan.
      if (single)
        return fff_swar(p, end, integer_only);
#endif
      return fff_head(p, end, end - p >= 16, exponent);
#endif
    }
  }
  return fff_empty_prefix();
}
FFF_TEMPLATE FFF_CX const FFF_CHAR *fff_skip_digits(const FFF_CHAR *p,
                                                    const FFF_CHAR *end) {
  FFF_IF(FFF_NARROW) {
    if (!FFF_CONSTANT()) {
#if defined(FFF_HAS_VECTOR)
#ifdef FFF_APPLE_NEON
      if (end - p >= 128)
        p = fff_skip128(p, end);
      while (end - p >= 64) {
        unsigned n = fff_run64(p);
        p += n;
        if (n != 64)
          return p;
        // A previous full block has already validated the overlap.
        if (end - p < 64)
          return p == end ? p : end - 64 + fff_run64(end - 64);
      }
#elif defined(FFF_INTEL_CLANG_AVX2)
      if (end - p >= 64)
        return fff_avx2_digits(p, end);
#endif
      while (end - p >= 16) {
#if defined(__aarch64__)
        uint8x16_t v = vsubq_u8(vld1q_u8((const uint8_t *)p), vdupq_n_u8(48));
        if (vmaxvq_u8(v) > 9)
          break;
#elif defined(__wasm_simd128__)
        if (wasm_v128_any_true(wasm_u8x16_gt(
                wasm_i8x16_sub(wasm_v128_load(p), wasm_i8x16_splat(48)),
                wasm_i8x16_splat(9))))
          break;
#else
        __m128i v = _mm_sub_epi8(_mm_loadu_si128((const __m128i *)p),
                                 _mm_set1_epi8(48));
        if (_mm_movemask_epi8(_mm_cmpgt_epi8(
                _mm_add_epi8(v, _mm_set1_epi8(-128)), _mm_set1_epi8(-119))))
          break;
#endif
        p += 16;
      }
#elif defined(FFF_SWAR) && !defined(FFF_DISABLE_SIMD)
      while (end - p >= 8 && !fff_nondigits(fff_swar_word(p)))
        p += 8;
#endif
    }
  }
  while (p != end && fff_digit(*p))
    ++p;
  return p;
}
FFF_TEMPLATE
FFF_CX bool fff_word(const FFF_CHAR *p, const FFF_CHAR *end, const char *s) {
  while (*s) {
    if (p == end || ((uint32_t)(*p++) | 32) != (uint32_t)(*s++))
      return false;
  }
  return true;
}
FFF_TEMPLATE
FFF_CX FFF_RESULT fff_special(const FFF_CHAR *first, const FFF_CHAR *p,
                              const FFF_CHAR *end, bool single, bool neg,
                              unsigned fmt) {
  uint64_t bits = single ? 0x7f800000u : 0x7ff0000000000000ULL;
  bits |= (uint64_t)neg << (single ? 31 : 63);
  if (!fff_has(fmt, FFF_NO_INFNAN)) {
    if (fff_word(p, end, "inf")) {
      p += 3;
      if (fff_word(p, end, "inity"))
        p += 5;
      FFF_RETURN(p, 0, bits);
    }
    if (fff_word(p, end, "nan")) {
      p += 3;
      if (p != end && *p == '(') {
        const FFF_CHAR *k = p + 1;
        while (k != end && (fff_digit(*k) || *k == '_' ||
                            (((uint32_t)(*k) | 32) - 'a' < 26)))
          ++k;
        if (k != end && *k == ')')
          p = k + 1;
      }
      FFF_RETURN(p, 0, bits | ((uint64_t)1 << (single ? 22 : 51)));
    }
  }
  FFF_RETURN(first, FFF_EINVAL, 0);
}
FFF_DATA uint32_t fff_ten[] = {1, 10, 100, 1000, 10000};
typedef struct {
  uint32_t part, count;
} fff_fragment;
FFF_INLINE bool fff_four_digits(uint32_t x) {
  return !(((x + 0x46464646u) | (x - 0x30303030u)) & 0x80808080u);
}
FFF_INLINE uint32_t fff_reduce_four(uint32_t x) {
  uint32_t pairs = (x * 10 + (x >> 8)) & 0x00ff00ffu;
  return (pairs & 255) * 100 + (pairs >> 16);
}
FFF_INLINE fff_fragment fff_unpack(uint32_t w) {
  unsigned bad = ((w + 0x46464646u) | (w - 0x30303030u)) & 0x80808080u;
  unsigned count = fff_ctz(bad | (1ULL << 32)) / 8;
  uint32_t x = (uint32_t)(((uint64_t)(w & 0x0f0f0f0f) << (32 - count * 8)));
  fff_fragment r = {fff_reduce_four(x), count};
  return r;
}
FFF_INLINE fff_fragment fff_four(const char *p) {
  uint32_t w;
  FFF_COPY(&w, p, 4);
  return fff_unpack(w);
}
FFF_TEMPLATE
FFF_FORCE FFF_CX int64_t fff_exponent(const FFF_CHAR **cursor,
                                      const FFF_CHAR *end) {
  const FFF_CHAR *t = *cursor;
#ifdef FFF_INTEL_CLANG_AVX2
  FFF_IF(FFF_NARROW) {
    // A complete signed suffix such as e+7 or E-123. Read from both
    // ends before resolving the sign. Shorter suffixes have zero weights
    // for the overlapping loads. In e+7 the middle byte is the sign.
    if (!FFF_CONSTANT() && (size_t)(end - t) - 3 < 3) {
      unsigned n = (unsigned)(end - t) - 2;
      unsigned first = (unsigned char)t[2] - '0';
      unsigned middle = (unsigned char)end[-2] - '0';
      unsigned last = (unsigned char)end[-1] - '0';
      bool neg = t[1] == '-';
      if (((*t | 32) == 'e') & (neg | (t[1] == '+')) & (first < 10) &
          ((middle < 10) | (n < 3)) & (last < 10)) {
        unsigned weight = n == 3 ? 100 : n == 2 ? 10 : 0;
        int value = (int)(first * weight + middle * (n == 3 ? 10 : 0) + last);
        *cursor = end;
        return neg ? -value : value;
      }
    }
  }
#endif
  if (*t != '+' && *t != '-')
    ++t;
  bool minus = t != end && *t == '-';
  if (t != end)
    t += (unsigned)(minus | (*t == '+'));
  FFF_IF(FFF_NARROW && FFF_LITTLE) {
    if (!FFF_CONSTANT() && end - t >= 4) {
      fff_fragment frag = fff_four(t);
      uint32_t part = frag.part, count = frag.count;
      if (count < 4) {
        if (count)
          *cursor = t + count;
        return minus ? -(int64_t)(part) : (int64_t)(part);
      }
    }
  }
  if (t == end || !fff_digit(*t))
    return 0;
  int64_t v = *t++ - '0';
  while (t != end && fff_digit(*t)) {
    if (v < ((int64_t)(1) << 59))
      v = v * 10 + (*t - '0');
    ++t;
  }
  *cursor = t;
  return minus ? -v : v;
}

// The caller has consumed at least one digit. A Fortran exponent may
// begin with a bare sign, so the byte before its digits may be the marker.
FFF_TEMPLATE
FFF_FORCE FFF_CX int64_t fff_decimal_exponent(const FFF_CHAR **cursor,
                                              const FFF_CHAR *end,
                                              bool explicit_marker) {
#ifdef FFF_APPLE_NEON
  FFF_IF(FFF_NARROW) {
    const FFF_CHAR *t = *cursor;
    if (explicit_marker && !FFF_CONSTANT() && (size_t)(end - t) - 3 < 3) {
      // Load from the end without waiting for the prefix length. For
      // "1e+7" the word overlaps the mantissa. Keep only the 1–3 digits.
      unsigned n = (unsigned)(end - t) - 2;
      uint32_t w;
      FFF_COPY(&w, end - 4, 4);
      unsigned shift = 32 - n * 8;
      unsigned sign = (w >> (shift - 8)) & 255;
      uint32_t mask = 0xffffffffu << shift;
      uint32_t x = (w & mask) | (0x30303030u & ~mask);
      if (((sign == '+') | (sign == '-')) & fff_four_digits(x)) {
        int value = (int)(((x >> 8) & 15) * 100 + ((x >> 16) & 15) * 10 +
                          ((x >> 24) & 15));
        *cursor = end;
        return sign == '-' ? -value : value;
      }
    }
  }
#else
  (void)explicit_marker;
#endif
  return fff_exponent(cursor, end);
}
