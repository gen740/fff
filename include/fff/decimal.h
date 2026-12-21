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
FFF_TEMPLATE
FFF_FORCE FFF_CX fff_prefix fff_initial(const FFF_CHAR *p, const FFF_CHAR *end,
                                        bool integer_only, bool single) {
  (void)single;
  FFF_IF(FFF_NARROW) {
    (void)integer_only;
    if (!FFF_CONSTANT() && end - p >= 4) {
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
      return fff_head(p, end, integer_only, end - p >= 16, single);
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
      while (end - p >= 64) {
        unsigned n = fff_run64(p);
        p += n;
        if (n != 64)
          return p;
        // A previous full block has already validated the overlap.
        if (end - p < 64)
          return p == end ? p : end - 64 + fff_run64(end - 64);
      }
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
  FFF_RETURN(first, EINVAL, 0);
}
FFF_DATA uint32_t fff_ten[] = {1, 10, 100, 1000, 10000};
typedef struct {
  uint32_t part, count;
} fff_fragment;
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
  memcpy(&w, p, 4);
  return fff_unpack(w);
}
FFF_TEMPLATE
FFF_FORCE FFF_CX int64_t fff_exponent(const FFF_CHAR **cursor,
                                      const FFF_CHAR *end) {
  const FFF_CHAR *t = *cursor;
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
#include "hex.h"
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
#include "integer.h"
#ifdef FFF_INT_AVX2
#include "integer64.h"
#endif
#include "short.h"

// At least 16 bytes have been consumed. For zero to three remaining
// bytes the overlapping word is shifted in 64 bits, including a shift by 32.
FFF_INLINE fff_fragment fff_integer_tail(const char *p, const char *end) {
  uint32_t w;
  if (end - p >= 4)
    memcpy(&w, p, 4);
  else {
    memcpy(&w, end - 4, 4);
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
    FFF_RETURN(first, EINVAL, 0);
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
          FFF_RETURN(first, EINVAL, 0);
        // With AVX2 the length check is independent of the SIMD stop mask.
        bool done = a.n < 16;
#ifdef FFF_INT_AVX2
        if (max_value > UINT32_MAX)
          done = end - first <= 16;
#endif
        if (done) {
          if (max_value < 9999999999999999ULL && m > limit)
            FFF_RETURN(p, ERANGE, 0);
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
          memcpy(&w, first + (len - 4), 4);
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
              FFF_RETURN(p, ERANGE, 0);
            FFF_RETURN(p, 0, neg ? 0 - m : m);
          }
        }
      }
    }
#else
    if (start == end || !fff_digit(*start))
      FFF_RETURN(first, EINVAL, 0);
    fff_prefix a = fff_initial(start, end, true, false);
    p += a.n;
    m = a.m;
    if (a.n && a.n < 16) {
      if (m > limit)
        FFF_RETURN(p, ERANGE, 0);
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
      FFF_RETURN(fff_skip_digits(p, end), ERANGE, 0);
    while (p != end && fff_digit(*p)) {
      unsigned d = *p++ - '0';
      if (m > limit / 10 || (m == limit / 10 && d > limit % 10))
        FFF_RETURN(fff_skip_digits(p, end), ERANGE, 0);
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
    FFF_RETURN(first, EINVAL, 0);
  if (overflow || m > limit)
    FFF_RETURN(p, ERANGE, 0);
  FFF_RETURN(p, 0, neg ? 0 - m : m);
}
