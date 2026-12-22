// For 1 <= e <= 19, the fixed integer has 16..22 digits and can
// exceed 64 bits. Split before shifting. The high part fits in 16
// digits. The overlapping copies write only the high part's span.
FFF_WRITER_SAVE FFF_INLINE char *fff_exact_large(char *p, uint64_t m, int e,
                                                 int point) {
  uint64_t low = (m % 100000000) << e;
  uint64_t high = ((m / 100000000) << e) + low / 100000000;
  uint64_t block[2];
  fff_digit_block(block, high, false);
  const char *buf = (const char *)block;
  FFF_COPY(p, buf + (24 - point), 8);
  FFF_COPY(p + point - 16, buf + 8, 8);
  fff_write_eight(p + point - 8, (unsigned)(low % 100000000));
  return p + point;
}

// Include the point only if the fractional part is nonzero. LLVM can
// otherwise turn this select into a branch on the number of zeros.
FFF_FORCE FFF_INLINE int fff_fixed_length(int dot, int with_point) {
#ifdef FFF_WRITE_CMOV
  int len = dot;
  __asm__("cmp{l %k2,%k1| %k1,%k2}\ncmovg{l %k1,%k0| %k0,%k1}"
          : "+r"(len)
          : "r"(with_point), "r"(dot + 1)
          : "cc");
  return len;
#else
  return with_point <= dot + 1 ? dot : with_point;
#endif
}
#ifdef FFF_VECTOR_DIGITS
#if defined(__aarch64__)
typedef uint8x16_t fff_digit_vector;
#elif defined(__wasm_simd128__)
typedef v128_t fff_digit_vector;
#else
typedef __m128i fff_digit_vector;
#endif
FFF_FORCE FFF_INLINE fff_digit_vector fff_point_vector(const uint64_t *words,
                                                       int dot, int skip) {
  // Skip leading padding in the shuffle itself. The out-of-range
  // selector marks the decimal point. It can fall past the output.
  const unsigned char *mask = fff_fixed_masks[dot] + skip;
#if defined(__aarch64__)
  uint8x16_t vec = vqtbx1q_u8(vdupq_n_u8('.'), vld1q_u8((const uint8_t *)words),
                              vld1q_u8(mask));
#elif defined(__wasm_simd128__)
  v128_t vec = wasm_u8x16_max(
      wasm_i8x16_swizzle(wasm_v128_load(words), wasm_v128_load(mask)),
      wasm_i8x16_splat('.'));
#else
  __m128i vec = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i *)words),
                                 _mm_loadu_si128((const __m128i *)mask));
  vec = _mm_max_epu8(vec, _mm_set1_epi8('.'));
#endif
  return vec;
}
#else
typedef struct {
  uint64_t lo, hi;
} fff_digit_vector;
FFF_FORCE FFF_INLINE fff_digit_vector fff_point_vector(const uint64_t *words,
                                                       int pos, int skip) {
  fff_digit_vector result;
  // Make room for the point across two words. The word containing
  // the point contributes only its bytes at and above the insertion.

  unsigned k = (pos & 7) * 8;
  uint64_t mask = ~0ULL << k;
  uint64_t m1 = pos >= 8 ? 0 : mask;
  uint64_t m2 = pos < 8 ? ~0ULL : pos == 16 ? 0 : mask;
  uint64_t dot = (uint64_t)'.' << k;
  uint64_t a = (words[0] & ~m1) | ((words[0] & m1) << 8) | (pos < 8 ? dot : 0);
  uint64_t b = (words[1] & ~m2) | ((words[1] & m2) << 8) |
               (pos < 8 ? words[0] >> 56 : dot & m2);

  // Keep the displaced 16th digit when skipping a leading zero.
  // Splitting the left shift keeps a zero skip defined in C.
  unsigned shift = 8 * skip;
  result.lo = (a >> shift) | ((b << 1) << (63 - shift));
  result.hi = (b >> shift) | (((words[1] >> 56) << 1) << (63 - shift));
  return result;
}
#endif

FFF_FORCE FFF_INLINE fff_digit_vector fff_fixed_digits(const uint64_t *words,
                                                       int dot, int skip,
                                                       bool single) {
#ifndef FFF_VECTOR_DIGITS
  if (single) {
    // Eight digits fit in one word. At dot == 8 the point falls
    // outside the word and the unsigned shift produces a zero mask.
    uint64_t x = words[0];
    uint64_t bit = (uint64_t)256 << ((dot - 1) * 8);
    uint64_t mask = 0 - bit;
    uint64_t y = (x & ~mask) | ((x & mask) << 8) | (bit * '.');
    unsigned shift = 8 * skip;
    uint64_t last = x >> 56;
    fff_digit_vector result;
    result.lo = (y >> shift) | ((last << 1) << (63 - shift));
    // Only a nine-byte result with no skipped zeros needs this byte.
    result.hi = last;
    return result;
  }
#else
  (void)single;
#endif
  return fff_point_vector(words, dot, skip);
}

// Try a decimal grid with step greater than one ULP. At most one
// grid point lies in the rounding interval. A coarser decimal would
// be on this same grid, so trimming zeros suffices.
FFF_FORCE FFF_INLINE char *fff_fixed_block(char *first, uint64_t m, int e,
                                           bool neg, bool single,
                                           bool overwrite) {
  unsigned index = (unsigned)(e + (single ? 23 : 52) + 7);
  if (FFF_WRITE_RARE(index >= (single ? 30u : 59u)))
    return NULL;
  fff_fixed_scale scale = single ? fff_fixed8[index] : fff_fixed16[index];
  // The low f+1 bits hold the final significand before a decimal
  // boundary. A borrow decrements the leading-zero count stored
  // in the next two bits, in parallel with the product.
  int dot = scale.layout >> 56;
  int skip = ((scale.layout - m) >> (single ? 24 : 53)) & 3;
  // With T = 2^(64+e) * 10^k, the upper endpoint (m + 1/2) * T
  // gives the candidate in its high word and the residue in its low
  // word. Form both directly, without propagating a rounding carry.
  uint64_t upper = 2 * m + 1;
  uint64_t half = scale.half;
  uint64_t shifted, z;
#if defined(__wasm__) || !defined(__SIZEOF_INT128__) || defined(FFF_PURE_C)
  if (single) {
    // All binary32 half steps have at least 32 trailing zero bits.
    uint64_t product = upper * (half >> 32);
    shifted = product << 32;
    z = product >> 32;
  } else
#endif
  {
    shifted = upper * half;
    z = fff_high_product(upper, half);
  }
  uint64_t words[2];
  int used = fff_digit_block(words, z, single);
  if (FFF_WRITE_RARE((shifted >> 1) >= half)) {
    if (dot == 1)
      return NULL;
    // Here T / 2^64 > 0.1. On a miss, rounding the residue to
    // tenths gives a final digit in [1,9] on the next finer grid.
    // Only 0.25 and 0.75 can tie in binary. Round to 2 and 8.
    uint64_t r = shifted - half;
    unsigned u = (unsigned)fff_high_product(r, 20);
    unsigned d = (u + (r != 0x4000000000000000ULL)) >> 1;
    fff_digit_vector vec = fff_fixed_digits(words, dot, skip, single);
    *first = '-';
    char *p = first + neg;
    int width = single ? 8 : 16;
    uint16_t pair =
        (uint16_t)((dot == width ? '.' : words[1] >> 56) | (('0' + d) << 8));
    // At most two leading zeros were skipped, so a full store fits.
    fff_copy_digits(p, &vec, single);
    FFF_COPY(p + width - skip, &pair, 2);
    return p + width + 2 - skip;
  }

  // Scientific can only be shorter if fixed adds at least five
  // trailing zeros. Let the general writer resolve those cases.
  if (FFF_WRITE_RARE(dot > used + 4))
    return NULL;
  int len = fff_fixed_length(dot, used + 1) - skip;
  fff_digit_vector vec = fff_fixed_digits(words, dot, skip, single);
  *first = '-';
  char *p = first + neg;
#if defined(FFF_WRITE_CMOV) || defined(FFF_APPLE_DIGITS)
  // Reuse both registers for the prefix stores and return value. Clang
  // otherwise recomputes the leading-zero count and base address.
  if (!overwrite || !single)
    __asm__("" : "+r"(len), "+r"(p));
#endif
  char last = (char)(words[1] >> 56);
  if (overwrite) {
    FFF_COPY(p, &vec, 16);
    if (!single)
      p[16] = last;
  } else {
    uint64_t dummy;
    char *trash = (char *)&dummy;
    if (!single) {
      FFF_COPY(fff_slot(p + 8, trash, len, 16), (const char *)&vec + 8, 8);
      *fff_slot(p + 16, trash, len, 17) = last;
    }
#ifdef FFF_VECTOR_DIGITS
    // One shuffle gathers the 8-, 4- and 2-byte stores for this prefix.
#if defined(__aarch64__)
    uint8x16_t parts = vqtbl1q_u8(vec, vld1q_u8(fff_parts[len & 7]));
#elif defined(__wasm_simd128__)
    v128_t parts = wasm_i8x16_swizzle(vec, wasm_v128_load(fff_parts[len & 7]));
#else
    __m128i parts = _mm_shuffle_epi8(
        vec, _mm_loadu_si128((const __m128i *)fff_parts[len & 7]));
#endif
    FFF_COPY(fff_slot(p + (len & 7), trash, len, 8), &parts, 8);
#if defined(__aarch64__)
    uint32_t four = vgetq_lane_u32(vreinterpretq_u32_u8(parts), 2);
    uint16_t two = vgetq_lane_u16(vreinterpretq_u16_u8(parts), 6);
    FFF_COPY(fff_slot(p + (len & 3), trash, len, 4), &four, 4);
    FFF_COPY(fff_slot(p + (len & 1), trash, len, 2), &two, 2);
#else
    FFF_COPY(fff_slot(p + (len & 3), trash, len, 4), (const char *)&parts + 8,
             4);
    FFF_COPY(fff_slot(p + (len & 1), trash, len, 2), (const char *)&parts + 12,
             2);
#endif
    *p = *(const char *)&vec;
#else
    fff_part(p, vec.lo, vec.hi, len);
#endif
  }
  return p + len;
}

// Binary32 with 0 <= e <= 6 is an exact 7..10 digit integer. A
// shorter scientific spelling would round from a multiple of 10^6
// (one digit followed by at least six zeros, or several digits
// followed by at least six zeros). Exclude a full ULP on either side.
FFF_FORCE FFF_INLINE char *fff_fixed_integer(char *first, uint32_t value,
                                             bool neg, bool overwrite) {
  if ((value + 64) % 1000000 <= 128)
    return NULL;
  unsigned hi = value / 100000000;
  unsigned skip = value < 10000000;
  unsigned n = (hi != 0) + (hi >= 10);
  uint64_t digits = fff_eightq(value - hi * 100000000) | 0x3030303030303030ULL;
  digits >>= 8 * skip;
  *first = '-';
  char *p = first + neg;
  FFF_COPY(p, fff_pairs + 2 * hi + (n == 1), 2);
  if (overwrite)
    FFF_COPY(p + n, &digits, 8);
  else {
    FFF_COPY(p + n, &digits, 4);
    uint32_t back = (uint32_t)(digits >> ((4 - skip) * 8));
    FFF_COPY(p + n + 4 - skip, &back, 4);
  }
  return p + n + 8 - skip;
}
