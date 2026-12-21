// Decimal int64 and uint64 on Intel AVX2. The caller checks for empty
// input and handles an optional leading plus for uint64 separately.
typedef struct {
  const char *ptr;
  uint64_t magnitude;
} fff_i64_tail;

// Return just a pointer and the magnitude. Signed overflow uses UINT64_MAX
// as a sentinel and consumes the remaining digits here. For unsigned input
// every magnitude is legal, so leave the pointer on the overflowing digit.
FFF_COLD_FN fff_i64_tail fff_i64_extend(const char *p, const char *end,
                                        bool neg, bool is_unsigned) {
  const uint64_t limit = is_unsigned ? UINT64_MAX : (uint64_t)INT64_MAX + neg;
  uint64_t m = 0;
  if (end - p >= 16) {
    fff_prefix a = fff_x86_integer_head(p, end, false, false);
    p += a.n;
    m = a.m;
    if (a.n < 16) {
      fff_i64_tail t = {p, m};
      return t;
    }
  }
  while (p != end && fff_digit(*p)) {
    unsigned digit = (unsigned)(*p - '0');
    if (m > limit / 10 || (m == limit / 10 && digit > limit % 10)) {
      if (!is_unsigned) {
        m = UINT64_MAX;
        p = fff_skip_digits(p, end);
      }
      break;
    }
    m = 10 * m + digit;
    ++p;
  }
  fff_i64_tail t = {p, m};
  return t;
}

FFF_TEMPLATE
FFF_FORCE FFF_INLINE FFF_RESULT fff_i64_rare(const FFF_CHAR *p,
                                             const FFF_CHAR *end, bool neg,
                                             bool sign, bool is_unsigned) {
  fff_i64_tail t = fff_i64_extend(p + sign, end, neg, is_unsigned);
  if (t.ptr == p + sign)
    FFF_RETURN(p, EINVAL, 0);
  if (is_unsigned) {
    if (t.ptr != end && fff_digit(*t.ptr))
      FFF_RETURN(fff_skip_digits(t.ptr, end), ERANGE, 0);
  } else if (t.magnitude == UINT64_MAX)
    FFF_RETURN(t.ptr, ERANGE, 0);
  FFF_RETURN(t.ptr, 0, neg ? 0 - t.magnitude : t.magnitude);
}

#if defined(__GNUC__)
#define FFF_I64_UNLIKELY(c) __builtin_expect((c), 0)
#else
#define FFF_I64_UNLIKELY(c) (c)
#endif
FFF_TEMPLATE
FFF_FORCE FFF_INLINE FFF_RESULT fff_x86_i64(const FFF_CHAR *p,
                                            const FFF_CHAR *end, bool neg,
                                            bool sign, bool is_unsigned) {
  const size_t n = (size_t)(end - p);
#if FFF_INT_KERNEL == 9
  if (!is_unsigned && n - 2 <= 14) {
    // Two adjacent masks share one cache line. Fill lanes 0..2 with
    // complete dwords and assemble the last 0..4 bytes in lane 3.
    const unsigned char *row = fff_i64_window[n];
    const char *pair = p + ((n - 2) & ~(size_t)3);
    __m128i mask = _mm_load_si128((const __m128i *)row);
    __m128i bytes = _mm_maskload_epi32((const int *)p, mask);
    __asm__("vpinsrw {$6,%1,%0,%0|%0,%0,%1,6}\n"
            "vpinsrw {$7,%2,%0,%0|%0,%0,%2,7}\n"
            "vpshufb {%3,%0,%0|%0,%0,%3}"
            : "+&x"(bytes)
            : "m"(*(const char (*)[2])pair), "m"(*(const char (*)[2])(end - 2)),
              "m"(*(const char (*)[16])(row + 16)));
    fff_prefix a = fff_x86_integer_reduce(bytes, sign);
    if (FFF_I64_UNLIKELY(a.n <= (int)sign))
      FFF_RETURN(p, EINVAL, 0);
    // Finish the sign here so the XMM case does not jump to the
    // sign correction at the end of the YMM reduction.
    uint64_t value = neg ? 0 - a.m : a.m;
    __asm__("" : "+r"(value));
    FFF_RETURN(p + a.n, 0, value);
  }
#endif
  if (FFF_I64_UNLIKELY(n - 2 >= 30)) {
    if (n >= 32)
      return fff_i64_rare(p, end, neg, sign, is_unsigned);
    if (!fff_digit(*p))
      FFF_RETURN(p, EINVAL, 0);
    FFF_RETURN(end, 0, (uint64_t)(*p - '0'));
  }

  __m256i bytes;
#if FFF_INT_KERNEL == 9
  if (!is_unsigned) {
    // For 17..31 bytes both 16-byte endpoints are in bounds. Discard
    // the overlap at the start of the second window and zero its tail.
    __m128i head = _mm_loadu_si128((const __m128i *)p);
    __m128i tail = _mm_loadu_si128((const __m128i *)(end - 16));
    __m128i select = _mm_load_si128((const __m128i *)(fff_i64_window[n] + 16));
    bytes = _mm256_set_m128i(_mm_shuffle_epi8(tail, select), head);
  } else
#endif
  {
    __m128i tail;
    // Load only complete dwords. Two overlapping 16-bit reads supply
    // the remaining 0..3 bytes, even for a two-byte span. The first
    // pair starts at the last multiple of 4 with two bytes available.
    const char *pair = p + ((n - 2) & ~(size_t)3);
#if FFF_INT_KERNEL == 7 || FFF_INT_KERNEL == 8
    // Read both pairs straight into XMM. The unused bytes stay zero.
    __asm__("vpinsrw {$0,%1,%3,%0|%0,%3,%1,0}\n"
            "vpinsrw {$1,%2,%0,%0|%0,%0,%2,1}"
            : "=&x"(tail)
            : "m"(*(const char (*)[2])(end - 2)), "m"(*(const char (*)[2])pair),
              "x"(_mm_setzero_si128()));
#else
    {
      uint16_t x, y;
      memcpy(&x, pair, 2);
      memcpy(&y, end - 2, 2);
      tail = _mm_insert_epi16(_mm_cvtsi32_si128(y), x, 1);
    }
#endif
    __m256i control = _mm256_load_si256((const __m256i *)fff_i64_load[n]);
    __m256i head = _mm256_maskload_epi32((const int *)p, control);
    __m256i last = _mm256_broadcastsi128_si256(tail);
    bytes = _mm256_or_si256(head, _mm256_shuffle_epi8(last, control));
  }
  __m256i bad = _mm256_cmpgt_epi8(_mm256_add_epi8(bytes, _mm256_set1_epi8(80)),
                                  _mm256_set1_epi8(-119));
  unsigned stops = (unsigned)_mm256_movemask_epi8(bad) & ~(unsigned)sign;
  // At least one zero byte follows the prefix, even for n == 31.
#if defined(__GNUC__) && !defined(FFF_NO_BUILTINS)
  unsigned taken = (unsigned)__builtin_ctz(stops);
#else
  unsigned taken = fff_ctz(stops);
#endif
  // The span length is available before the stop mask. Test it first,
  // then account for delimiters and leading zeros on long inputs.
  const unsigned max_digits = 19u + is_unsigned;
  if (FFF_I64_UNLIKELY(n - sign > max_digits)) {
    if (taken == n && p[sign] != '0')
      FFF_RETURN(end, ERANGE, 0);
    if (taken > max_digits + sign) {
      if (p[sign] != '0')
        FFF_RETURN(p + taken, ERANGE, 0);
      return fff_i64_rare(p, end, neg, sign, is_unsigned);
    }
  }
  if (FFF_I64_UNLIKELY(taken <= sign))
    FFF_RETURN(p, EINVAL, 0);

  // Right-align the prefix in three groups of up to 8, 8 and 4 digits.
  // The sign becomes zero. Both halves reduce independently.
  const unsigned char *row = fff_i64_digits[taken];
  __m256i d = _mm256_subs_epu8(bytes, _mm256_set1_epi8('0'));
  d = _mm256_shuffle_epi8(d, _mm256_loadu_si256((const __m256i *)row));
#if FFF_INT_KERNEL == 7
  __m256i halves = d;
  __asm__("vpmaddubsw {%1,%0,%0|%0,%0,%1}\n"
          "vpmaddwd {%2,%0,%0|%0,%0,%2}\n"
          "vpackssdw %0,%0,%0\n"
          "vpmaddwd {%3,%0,%0|%0,%0,%3}"
          : "+&x"(halves)
          : "x"(_mm256_set1_epi16(0x010a)), "x"(_mm256_set1_epi32(0x00010064)),
            "x"(_mm256_set1_epi32(0x00012710)));
#else
  __m256i pairs = _mm256_maddubs_epi16(d, _mm256_set1_epi16(0x010a));
  __m256i groups = _mm256_madd_epi16(pairs, _mm256_set1_epi32(0x00010064));
  __m256i halves = _mm256_madd_epi16(_mm256_packs_epi32(groups, groups),
                                     _mm256_set1_epi32(0x00012710));
#endif
  uint64_t both = (uint64_t)_mm_cvtsi128_si64(_mm256_castsi256_si128(halves));
  uint64_t front = (uint32_t)both * 100000000ULL + (both >> 32);
  uint32_t scale;
  memcpy(&scale, row + 28, 4);
  uint32_t tail_value = (uint32_t)_mm256_extract_epi32(halves, 4);
  uint64_t m = front * scale + tail_value;
  if (is_unsigned) {
    // Check the two pieces separately. The combined product may already
    // have wrapped for an out-of-range 20-digit unsigned integer.
    if (FFF_I64_UNLIKELY((unsigned)(taken == 20) &
                         (front >= UINT64_MAX / 10000))) {
      if (front > UINT64_MAX / 10000 || tail_value > UINT64_MAX % 10000)
        FFF_RETURN(p + taken, ERANGE, 0);
    }
    FFF_RETURN(p + taken, 0, m);
  }

  // The 19-digit magnitude fits uint64_t. Only INT64_MIN may set bit 63.
  if (FFF_I64_UNLIKELY(m > INT64_MAX)) {
    if (!neg || m != (1ULL << 63))
      FFF_RETURN(p + taken, ERANGE, 0);
  }
  FFF_RETURN(p + taken, 0, neg ? 0 - m : m);
}
#undef FFF_I64_UNLIKELY
