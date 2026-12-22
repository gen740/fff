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
#ifdef FFF_APPLE_NEON
FFF_INLINE void fff_mask_intrinsic(uint8x16_t bytes, bool neg,
                                   uint8x16_t *digits, int *point, int *stop) {
  *digits = vsubq_u8(bytes, vdupq_n_u8(48));
  uint8x16_t bad = vcgtq_u8(*digits, vdupq_n_u8(9));
  uint8x16_t points = vceqq_u8(bytes, vdupq_n_u8(46));
  uint64_t mask =
      vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(bad), 4))[0] &
      (0x1111111111111111ULL ^ (uint64_t)neg);
  uint64_t matches =
      vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(points), 4))[0];
  int dot = fff_ctz(mask) / 4;
  int n = (int)fff_ctz(mask & ~(matches & (0 - matches))) / 4;
  *point = dot;
  *stop = n;
}
#endif
FFF_INLINE fff_prefix fff_head(const char *p, const char *end,
                               bool integer_only, bool full, bool single) {
  (void)single;
  (void)integer_only;
  ptrdiff_t len = end - p;

  // Load before resolving the sign: the load address never depends on *p.
  bool neg = *p == '-';
#if defined(__aarch64__)
  uint8x16_t bytes;
  if (full)
    bytes = vld1q_u8((const uint8_t *)(p));
  else {
    if (len >= 8)
      bytes = vcombine_u8(vld1_u8((const uint8_t *)(p)),
                          vld1_u8((const uint8_t *)(end - 8)));
    else {
      uint32_t a, b;
      memcpy(&a, p, 4);
      memcpy(&b, end - 4, 4);
      bytes = vreinterpretq_u8_u32(vcombine_u32(
          vcreate_u32((uint64_t)a | ((uint64_t)b << 32)), vdup_n_u32(0)));
    }
    bytes = vqtbl1q_u8(bytes, vld1q_u8(fff_splice[len]));
  }
#ifdef FFF_APPLE_NEON
  uint8x16_t d;
  int dot, n;
  // The matched intrinsic implementation ties the scheduled mask on binary32.
  if (single)
    fff_mask_intrinsic(bytes, neg, &d, &dot, &n);
  else
    fff_stops(bytes, &d, neg, &dot, &n);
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
  if (full)
    bytes = _mm_loadu_si128((const __m128i *)(p));
  else {
    if (len >= 8)
      bytes = _mm_unpacklo_epi64(_mm_loadl_epi64((const __m128i *)(p)),
                                 _mm_loadl_epi64((const __m128i *)(end - 8)));
    else {
      int a, b;
      memcpy(&a, p, 4);
      memcpy(&b, end - 4, 4);
      bytes = _mm_unpacklo_epi32(_mm_cvtsi32_si128(a), _mm_cvtsi32_si128(b));
    }
    bytes = _mm_shuffle_epi8(
        bytes, _mm_loadu_si128((const __m128i *)(fff_splice[len])));
  }
  __m128i d = _mm_sub_epi8(bytes, _mm_set1_epi8('0'));
  // Rotating the unsigned range by 128 maps digits to [-128,-119].
  __m128i biased = _mm_add_epi8(d, _mm_set1_epi8(-128));
  unsigned mask = (unsigned)(_mm_movemask_epi8(
      _mm_cmpgt_epi8(biased, _mm_set1_epi8(-119))));
  mask |= 1u << 16;
  const unsigned stride = 1;
#endif
#ifndef FFF_APPLE_NEON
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
  uint8x16_t control = vld1q_u8(fff_indices[neg][n][dot]);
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
  const unsigned char *idx = fff_indices[neg][n][dot];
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
