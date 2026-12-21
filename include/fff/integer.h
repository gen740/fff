// Shared eight-digit reduction for integer prefixes and short decimals.
FFF_INLINE uint64_t fff_integer_pack(uint64_t x) {
  // Form four two-digit numbers. Even and odd pairs contribute independently
  // to the high half of the sum. The low half is at most 9999.
  x &= 0x0f0f0f0f0f0f0f0fULL;
  x = x * 10 + (x >> 8);
  uint64_t even = x & 0x000000ff000000ffULL;
  uint64_t odd = (x >> 16) & 0x000000ff000000ffULL;
  return (even * (100 + (1000000ULL << 32)) + odd * (1 + (10000ULL << 32))) >>
         32;
}

#if defined(FFF_INT_KERNEL) && FFF_INT_KERNEL >= 4
// Combine 16 digits into two 8-digit lanes. Both paths use the same weights.
FFF_FORCE FFF_INLINE uint64_t fff_x86_integer_lanes(__m128i d) {
#if FFF_INT_KERNEL == 5 || FFF_INT_KERNEL == 7
  uint64_t both;
  __asm__("vpmaddubsw {%2,%0,%0|%0,%0,%2}\n"
          "vpmaddwd {%3,%0,%0|%0,%0,%3}\n"
          "vpackssdw %0,%0,%0\n"
          "vpmaddwd {%4,%0,%0|%0,%0,%4}\n"
          "vmovq {%0,%1|%1,%0}"
          : "+&x"(d), "=r"(both)
          : "x"(_mm_set1_epi16(0x010a)), "x"(_mm_set1_epi32(0x00010064)),
            "x"(_mm_set1_epi32(0x00012710)));
  return both;
#else
  __m128i pairs = _mm_maddubs_epi16(d, _mm_set1_epi16(0x010a));
  __m128i groups = _mm_madd_epi16(pairs, _mm_set1_epi32(0x00010064));
  __m128i halves = _mm_madd_epi16(_mm_packs_epi32(groups, groups),
                                  _mm_set1_epi32(0x00012710));
  return (uint64_t)_mm_cvtsi128_si64(halves);
#endif
}

FFF_FORCE FFF_INLINE fff_prefix fff_x86_integer_reduce(__m128i bytes,
                                                       bool sign) {
  __m128i bad = _mm_cmpgt_epi8(_mm_add_epi8(bytes, _mm_set1_epi8(80)),
                               _mm_set1_epi8(-119));
  unsigned mask = (unsigned)_mm_movemask_epi8(bad);
  int n = (int)fff_ctz((mask & ~(unsigned)sign) | 65536u);
  // Saturation maps either accepted sign to zero. All other non-digits
  // are excluded by the shuffle, including the padding lanes.
  static const uint8_t index[32] = {128, 128, 128, 128, 128, 128, 128, 128,
                                    128, 128, 128, 128, 128, 128, 128, 128,
                                    0,   1,   2,   3,   4,   5,   6,   7,
                                    8,   9,   10,  11,  12,  13,  14,  15};
  __m128i d = _mm_subs_epu8(bytes, _mm_set1_epi8('0'));
  d = _mm_shuffle_epi8(d, _mm_loadu_si128((const __m128i *)(index + n)));
  uint64_t both = fff_x86_integer_lanes(d);
  uint64_t m = (uint64_t)(uint32_t)both * 100000000 + (both >> 32);
  fff_prefix result = {m, n, n};
  return result;
}

// Include the optional sign in the window. The input loads depend only on
// the span length and the first bad byte determines the consumed length.
FFF_FORCE FFF_INLINE fff_prefix fff_x86_integer_head(const char *p,
                                                     const char *end, bool sign,
                                                     bool short_u32) {
  ptrdiff_t len = end - p;
  if (len < 4) {
    // Nonempty. The middle and last bytes may duplicate earlier bytes.
    uint32_t w = (uint8_t)p[0] | ((uint32_t)(uint8_t)p[len / 2] << 8) |
                 ((uint32_t)(uint8_t)end[-1] << 16);
    if (short_u32 && !sign) {
      // Complete unsigned tokens need no stop count. When len == 2 the
      // middle and last byte both contain the units digit.
      uint32_t x = w ^ 0x303030u;
      if (!(((x + 0x767676u) | x) & 0x808080u)) {
        static const unsigned weight[] = {0, 1, 10, 100};
        unsigned v = (x & 255) * weight[len] +
                     (len == 3   ? ((x >> 8) & 255) * 10 + (x >> 16)
                      : len == 2 ? x >> 16
                                 : 0);
        fff_prefix full = {v, (int)len, (int)len};
        return full;
      }
    }
    w &= (1u << (len * 8)) - 1;
    w ^= sign ? (unsigned)(*p ^ '0') : 0;
    fff_fragment part = fff_unpack(w);
    fff_prefix tiny = {part.part, (int)part.count, (int)part.count};
    return tiny;
  }
  __m128i bytes;
  if (len > 16) {
    bytes = _mm_loadu_si128((const __m128i *)p);
  } else {
    // Enable only complete 4-byte lanes. Insert the last four bytes in
    // lane 3, then drop duplicates and zero-fill beyond the supplied span.
    int last;
    memcpy(&last, end - 4, 4);
    __m128i active =
        _mm_cmpgt_epi32(_mm_set1_epi32((int)len), _mm_setr_epi32(3, 7, 11, 16));
    bytes = _mm_maskload_epi32((const int *)p, active);
    bytes = _mm_insert_epi32(bytes, last, 3);
    bytes = _mm_shuffle_epi8(
        bytes, _mm_loadu_si128((const __m128i *)fff_int_splice[len - 4]));
  }
  return fff_x86_integer_reduce(bytes, sign);
}
#elif defined(FFF_INT_KERNEL) && FFF_INT_KERNEL > 0
// Only the first failure matters. Lower digit lanes cannot produce carries
// or borrows into it. Subtract zero from a sign to avoid a borrow into byte 1.
FFF_INLINE uint64_t fff_integer_stops(uint64_t a, uint64_t clear) {
  return ((a - (0x3030303030303030ULL & ~clear)) |
          (a + 0x4646464646464646ULL)) &
         0x8080808080808080ULL & ~clear;
}

FFF_INLINE fff_prefix fff_integer_partial(uint64_t a, uint64_t stops) {
  int n = fff_ctz(stops) / 8;
  fff_prefix r = {n ? fff_integer_pack(a << ((8 - n) * 8)) : 0, n, n};
  return r;
}

// The caller supplies at least four bytes. Count the sign in the window and
// replace it with zero so neither load address nor tail depends on the sign.
FFF_FORCE FFF_INLINE fff_prefix fff_integer_head(const char *p, const char *end,
                                                 bool sign, bool use_neon) {
  (void)use_neon;
  ptrdiff_t len = end - p;
  uint64_t clear = (uint64_t)sign * 255;
  if (len < 8) {
    uint32_t x, y;
    memcpy(&x, p, 4);
    memcpy(&y, end - 4, 4);
    uint64_t a = x | ((uint64_t)y << ((len - 4) * 8));
    return fff_integer_partial(a & ~clear, fff_integer_stops(a, clear));
  }
#if FFF_INT_KERNEL >= 2
  if (use_neon) {
    uint8x16_t bytes;
    if (len >= 16)
      bytes = vld1q_u8((const uint8_t *)p);
    else {
      bytes = vcombine_u8(vld1_u8((const uint8_t *)p),
                          vld1_u8((const uint8_t *)(end - 8)));
      bytes = vqtbl1q_u8(bytes, vld1q_u8(fff_splice[len]));
    }
    // SHRN leaves four identical bits per byte. Keep only the first.
    uint64_t keep = 0x1111111111111111ULL ^ (uint64_t)sign;
#if FFF_INT_KERNEL == 3
    uint8x16_t d, bad, tmp;
    uint64_t stops;
    __asm__("sub %0.16b,%4.16b,%5.16b\n"
            "cmhi %1.16b,%0.16b,%6.16b\n"
            "shrn %2.8b,%1.8h,#4\n"
            "bic %0.16b,%0.16b,%1.16b\n"
            "fmov %3,%d2\n"
            "and %3,%3,%7"
            : "=&w"(d), "=&w"(bad), "=&w"(tmp), "=&r"(stops)
            : "w"(bytes), "w"(vdupq_n_u8(48)), "w"(vdupq_n_u8(9)), "r"(keep));
#else
    uint8x16_t d = vsubq_u8(bytes, vdupq_n_u8(48));
    uint8x16_t bad = vcgtq_u8(d, vdupq_n_u8(9));
    uint64_t stops =
        vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(bad), 4))[0] &
        keep;
#endif
    // The splice pads with NUL, which always sets a stop. An empty mask
    // therefore proves both 8-byte reads are in bounds.
    if (!stops) {
      uint64_t a = fff_swar_word(p) & ~clear, b = fff_swar_word(p + 8);
      fff_prefix full = {fff_integer_pack(a) * 100000000 + fff_integer_pack(b),
                         16, 16};
      return full;
    }
    // Clear the sign with the same comparison that located the delimiter.
    // Sliding the 16-byte lookup across these indices right-aligns n digits.
    static const uint8_t index[32] = {255, 255, 255, 255, 255, 255, 255, 255,
                                      255, 255, 255, 255, 255, 255, 255, 255,
                                      0,   1,   2,   3,   4,   5,   6,   7,
                                      8,   9,   10,  11,  12,  13,  14,  15};
    int n = fff_ctz(stops) / 4;
#if FFF_INT_KERNEL != 3
    d = vbicq_u8(d, bad);
#endif
    uint8x16_t digits = vqtbl1q_u8(d, vld1q_u8(index + n));
    fff_prefix partial = {fff_arm_digits(digits), n, n};
    return partial;
  }
#endif
  uint64_t a = fff_swar_word(p);
  uint64_t left = fff_integer_stops(a, clear);
  a &= ~clear;
  if (left)
    return fff_integer_partial(a, left);
  // For an exact 8..11 byte token the last word overlaps digits already
  // checked. Use the known length to align the remaining 0..3 digits.
  // A delimiter in the word falls through to the general prefix scan.
  if (len < 12) {
    uint32_t w;
    memcpy(&w, end - 4, 4);
    if (!(((w + 0x46464646u) | (w - 0x30303030u)) & 0x80808080u)) {
      unsigned n = (unsigned)len - 8;
      uint32_t x = w & (uint32_t)(0x0f0f0f0fULL << ((4 - n) * 8));
      fff_prefix exact = {fff_integer_pack(a) * fff_ten[n] + fff_reduce_four(x),
                          (int)len, (int)len};
      return exact;
    }
  }
  uint64_t b = 0;
  if (len >= 16)
    b = fff_swar_word(p + 8);
  else if (len > 8)
    b = fff_swar_word(end - 8) >> ((16 - len) * 8);
  uint64_t right = fff_integer_stops(b, 0);
  if (!right) {
    fff_prefix full = {fff_integer_pack(a) * 100000000 + fff_integer_pack(b),
                       16, 16};
    return full;
  }
  int n = fff_ctz(right) / 8;
  static const uint32_t power[] = {1,      10,      100,      1000,     10000,
                                   100000, 1000000, 10000000, 100000000};
  uint64_t second = n ? b << ((8 - n) * 8) : 0;
  fff_prefix r = {fff_integer_pack(a) * power[n] + fff_integer_pack(second),
                  8 + n, 8 + n};
  return r;
}
#endif
