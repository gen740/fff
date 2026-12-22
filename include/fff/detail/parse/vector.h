#include "../tables/shuffle.inc"
#if defined(__aarch64__)
FFF_INLINE uint64_t fff_arm_digits(uint8x16_t digits) {
  uint8x16_t pairs =
      vmulq_u8(digits, vreinterpretq_u8_u16(vdupq_n_u16(0x010a)));
#if defined(__ARM_FEATURE_DOTPROD)
  uint32x4_t groups = vdotq_u32(vdupq_n_u32(0), pairs,
                                vreinterpretq_u8_u32(vdupq_n_u32(0x01016464)));
#else
  uint32x4_t groups = vpaddlq_u16(vmulq_u16(
      vpaddlq_u8(pairs), vreinterpretq_u16_u32(vdupq_n_u32(0x00010064))));
#endif
  const uint32x4_t weights = {10000, 1, 10000, 1};
  uint64x2_t halves = vpaddlq_u32(vmulq_u32(groups, weights));
  return halves[0] * 100000000 + halves[1];
}
#endif
#ifdef FFF_INTEL_CLANG_AVX2
// Load 2..16 bytes, zero-filling unused lanes. All unmasked accesses stay
// within the span, including the two overlapping pairs for lengths 2 and 3.
FFF_FORCE FFF_INLINE __m128i fff_x86_window(const char *p, const char *end) {
  const size_t n = (size_t)(end - p);
  // Fill lanes 0..2 with complete dwords and assemble the last 0..4 bytes in
  // lane 3.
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
  return bytes;
}
#endif

FFF_INLINE fff_prefix fff_head(const char *p, const char *end, bool full,
                               bool *exponent) {
  const bool integer_only = !exponent;
  (void)integer_only;
  ptrdiff_t len = end - p;

  // Load before resolving the sign: the load address never depends on *p.
  bool neg = *p == '-';
#if defined(__aarch64__)
  uint8x16_t bytes;
  if (full)
    bytes = vld1q_u8((const uint8_t *)p);
#ifdef FFF_APPLE_NEON
  else if (len < 4) {
    // Three bounded byte loads cover any nonempty span up to three bytes.
    uint32_t word = (uint8_t)p[0] | ((uint32_t)(uint8_t)p[len / 2] << 8) |
                    ((uint32_t)(uint8_t)end[-1] << 16);
    word &= (1u << (8 * len)) - 1;
    bytes = vreinterpretq_u8_u32(vsetq_lane_u32(word, vdupq_n_u32(0), 0));
  }
#endif
  else {
    if (len >= 8)
      bytes = vcombine_u8(vld1_u8((const uint8_t *)(p)),
                          vld1_u8((const uint8_t *)(end - 8)));
    else {
      uint32_t a, b;
      FFF_COPY(&a, p, 4);
      FFF_COPY(&b, end - 4, 4);
      bytes = vreinterpretq_u8_u32(vcombine_u32(
          vcreate_u32((uint64_t)a | ((uint64_t)b << 32)), vdup_n_u32(0)));
    }
    bytes = vqtbl1q_u8(bytes, vld1q_u8(fff_splice[len]));
  }
#ifdef FFF_APPLE_NEON
  uint8x16_t d;
  int dot, n;
  // Integer callers use fff_swar on this target.
  fff_stops(bytes, &d, neg, &dot, &n, exponent);
#else
  uint8x16_t d = vsubq_u8(bytes, vdupq_n_u8(48));
  uint8x16_t bad = vcgtq_u8(d, vdupq_n_u8(9));
  uint64_t mask =
      0x1111111111111111ULL &
      vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(bad), 4))[0];
  const unsigned stride = 4;
#endif
#elif defined(__wasm_simd128__)
  v128_t bytes;
  if (full)
    bytes = wasm_v128_load(p);
  else {
    bytes = len >= 8
                ? wasm_v128_load64_lane(end - 8, wasm_v128_load64_zero(p), 1)
                : wasm_v128_load32_lane(end - 4, wasm_v128_load32_zero(p), 1);
    bytes = wasm_i8x16_swizzle(bytes, wasm_v128_load(fff_splice[len]));
  }
  v128_t d = wasm_i8x16_sub(bytes, wasm_i8x16_splat(48));
  unsigned mask =
      wasm_i8x16_bitmask(wasm_u8x16_gt(d, wasm_i8x16_splat(9))) | (1u << 16);
  const unsigned stride = 1;
#else
  __m128i bytes;
#ifdef FFF_INTEL_CLANG_AVX2
  if (len == 1)
    bytes = _mm_cvtsi32_si128((uint8_t)*p);
  else if (!full)
    bytes = fff_x86_window(p, end);
  else
    bytes = _mm_loadu_si128((const __m128i *)p);
#else
  if (full)
    bytes = _mm_loadu_si128((const __m128i *)(p));
  else {
    if (len >= 8)
      bytes = _mm_unpacklo_epi64(_mm_loadl_epi64((const __m128i *)(p)),
                                 _mm_loadl_epi64((const __m128i *)(end - 8)));
    else {
      int a, b;
      FFF_COPY(&a, p, 4);
      FFF_COPY(&b, end - 4, 4);
      bytes = _mm_unpacklo_epi32(_mm_cvtsi32_si128(a), _mm_cvtsi32_si128(b));
    }
    bytes = _mm_shuffle_epi8(
        bytes, _mm_loadu_si128((const __m128i *)(fff_splice[len])));
  }
#endif
  __m128i d = _mm_sub_epi8(bytes, _mm_set1_epi8('0'));
  // Rotating the unsigned range by 128 maps digits to [-128,-119].
  __m128i biased = _mm_add_epi8(d, _mm_set1_epi8(-128));
  unsigned mask = (unsigned)(_mm_movemask_epi8(
      _mm_cmpgt_epi8(biased, _mm_set1_epi8(-119))));
  mask |= 1u << 16;
#ifndef FFF_INTEL_CLANG_AVX2
  const unsigned stride = 1;
#endif
#endif
#ifdef FFF_INTEL_CLANG_AVX2
  // Remove only the first point from the stop mask, leaving any earlier
  // delimiter intact. Check E/e in the stopping lane in the same window.
  mask &= ~(unsigned)neg;
  unsigned points =
      (unsigned)_mm_movemask_epi8(_mm_cmpeq_epi8(bytes, _mm_set1_epi8('.')));
  int dot = (int)fff_ctz(mask);
  unsigned stops = mask & ~(points & (0u - points));
  int n = integer_only ? dot : (int)fff_ctz(stops);
  if (!integer_only) {
    __m128i lower = _mm_or_si128(bytes, _mm_set1_epi8(32));
    unsigned matches =
        (unsigned)_mm_movemask_epi8(_mm_cmpeq_epi8(lower, _mm_set1_epi8('e')));
    *exponent = (matches & stops & (0u - stops)) != 0;
  }
#elif !defined(FFF_APPLE_NEON)
  mask &= ~(uint64_t)(neg);
  int dot = fff_ctz(mask) / stride;
  int second = fff_ctz(mask & (mask - 1)) / stride;
  int n = dot;
  if (!integer_only && dot < 16 && (full || dot < len) && p[dot] == '.')
    n = second;
#endif
  if (dot <= neg)
    return fff_empty_prefix();
#if defined(__aarch64__)
#ifdef FFF_APPLE_NEON
  // The only non-digit retained by the unsigned shuffle is a leading
  // minus. Its digit value is -3, so clamp it to zero.
  d = vreinterpretq_u8_s8(vmaxq_s8(vreinterpretq_s8_u8(d), vdupq_n_s8(0)));
  uint8x16_t control = vld1q_u8(fff_indices[0][n][dot]);
#else
  const unsigned char *idx = fff_indices[0][n - neg][dot - neg];
  uint8x16_t control = vaddq_u8(vld1q_u8(idx), vdupq_n_u8(neg));
#endif
  uint8x16_t digits = vqtbl1q_u8(d, control);
  uint64_t m = fff_arm_digits(digits);
#elif defined(__wasm_simd128__)
  v128_t digits =
      wasm_i8x16_swizzle(d, wasm_v128_load(fff_indices[neg][n][dot]));
  // (a + 256*b) * (1 + 256*10) has 10*a + b in its high byte.
  v128_t pairs =
      wasm_u16x8_shr(wasm_i16x8_mul(digits, wasm_i16x8_splat(2561)), 8);
  v128_t groups = wasm_i32x4_dot_i16x8(pairs, wasm_i32x4_splat(0x10064));
  v128_t halves = wasm_i32x4_dot_i16x8(wasm_i16x8_narrow_i32x4(groups, groups),
                                       wasm_i32x4_splat(0x12710));
  uint64_t m = (uint64_t)(wasm_u32x4_extract_lane(halves, 0)) * 100000000 +
               wasm_u32x4_extract_lane(halves, 1);
#else
#ifdef FFF_INTEL_CLANG_AVX2
  // Saturation turns the optional minus into a leading zero.
  d = _mm_subs_epu8(bytes, _mm_set1_epi8('0'));
  const unsigned char *idx = fff_indices[0][n][dot];
#else
  const unsigned char *idx = fff_indices[neg][n][dot];
#endif
  __m128i control = _mm_loadu_si128((const __m128i *)(idx));
  __m128i digits = _mm_shuffle_epi8(d, control);
  __m128i pairs = _mm_maddubs_epi16(digits, _mm_set1_epi16(0x010a));
  __m128i groups = _mm_madd_epi16(pairs, _mm_set1_epi32(0x00010064));
  __m128i halves = _mm_madd_epi16(_mm_packs_epi32(groups, groups),
                                  _mm_set1_epi32(0x00012710));
  uint64_t m = (uint64_t)(_mm_cvtsi128_si32(halves)) * 100000000 +
               _mm_cvtsi128_si32(_mm_srli_si128(halves, 4));
#endif
  fff_prefix result = {m, n, dot};
  return result;
}

#ifdef FFF_INTEL_CLANG_AVX2
// Adding 80 maps '0'..'9' to the ten smallest signed bytes, -128..-119.
// A signed maximum can therefore test several vectors at once.
FFF_FORCE FFF_INLINE __m256i fff_biased(const char *p) {
  return _mm256_add_epi8(_mm256_loadu_si256((const __m256i *)p),
                         _mm256_set1_epi8(80));
}
FFF_FORCE FFF_INLINE __m256i fff_max64(const char *p) {
  return _mm256_max_epi8(fff_biased(p), fff_biased(p + 32));
}
FFF_FORCE FFF_INLINE uint32_t fff_bad_mask(__m256i v) {
  return (uint32_t)_mm256_movemask_epi8(
      _mm256_cmpgt_epi8(v, _mm256_set1_epi8(-119)));
}

// At least 64 bytes remain. Check 256 bytes per iteration, then
// locate the first non-digit in the remaining (possibly partial) block.
FFF_FORCE FFF_INLINE const char *fff_avx2_digits(const char *p,
                                                 const char *end) {
  while (end - p >= 256) {
    __m256i lo = _mm256_max_epi8(fff_max64(p), fff_max64(p + 64));
    __m256i hi = _mm256_max_epi8(fff_max64(p + 128), fff_max64(p + 192));
    if (fff_bad_mask(_mm256_max_epi8(lo, hi))) {
      // A stop is guaranteed inside this block. Narrowing the bound also
      // lets Clang advance p without waiting for the previous mask.
      end = p + 256;
      break;
    }
    p += 256;
  }
  for (;;) {
    if (p == end)
      return p;
    // Only bytes already known to be digits overlap the last load.
    if (end - p < 64)
      p = end - 64;
    __m256i a = fff_biased(p), b = fff_biased(p + 32);
    if (fff_bad_mask(_mm256_max_epi8(a, b))) {
      uint64_t mask = fff_bad_mask(a) | ((uint64_t)fff_bad_mask(b) << 32);
      return p + fff_ctz(mask);
    }
    p += 64;
  }
}
#endif
