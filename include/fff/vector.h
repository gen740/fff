#include "shuffle.inc"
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
#if defined(__aarch64__) && (defined(FFF_MASK) || defined(FFF_LOCAL_APPLE))
FFF_INLINE void fff_mask_intrinsic(uint8x16_t bytes, bool neg,
                                   bool integer_only, uint8x16_t *digits,
                                   int *point, int *stop) {
  *digits = vsubq_u8(bytes, vdupq_n_u8(48));
  uint8x16_t bad = vcgtq_u8(*digits, vdupq_n_u8(9));
  uint8x16_t points = vceqq_u8(bytes, vdupq_n_u8(46));
  uint64_t mask =
      vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(bad), 4))[0] &
      (0x1111111111111111ULL ^ (uint64_t)neg);
  uint64_t matches =
      vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(points), 4))[0];
  int dot = fff_ctz(mask) / 4;
#if defined(FFF_FIRST_DOT) || defined(FFF_LOCAL_APPLE)
  int n =
      integer_only ? dot : (int)fff_ctz(mask & ~(matches & (0 - matches))) / 4;
#else
  int n = integer_only
              ? dot
              : (int)fff_ctz((mask & ~matches) | (mask & (mask - 1))) / 4;
#endif
  *point = dot;
  *stop = n;
}
#endif
FFF_INLINE fff_prefix fff_head(const char *p, const char *end,
                               bool integer_only, bool full, bool single) {
  (void)single;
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
#if defined(FFF_NIBBLE)
  uint8x16_t d = vsubq_u8(bytes, vdupq_n_u8(48));
  uint8x16_t bad = vcgtq_u8(d, vdupq_n_u8(9));
  uint8x16_t marker =
      vbslq_u8(vceqq_u8(bytes, vdupq_n_u8(46)), vdupq_n_u8(17), bad);
  uint64_t mask =
      vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(marker), 4))[0] &
      ~(uint64_t)(neg * 15u);
  int dot = fff_ctz(mask) / 4;
  int n = integer_only ? dot : (int)fff_ctz(mask & (mask - 1)) / 4;
#elif defined(FFF_MASK)
  uint8x16_t d;
  int n, dot;
  fff_mask_intrinsic(bytes, neg, integer_only, &d, &dot, &n);
#elif defined(FFF_STOPS)
  uint8x16_t d;
  int dot, n;
#ifdef FFF_LOCAL_APPLE
  // The matched intrinsic implementation ties the scheduled mask on binary32.
  if (single)
    fff_mask_intrinsic(bytes, neg, false, &d, &dot, &n);
  else
#endif
      if (integer_only) {
    d = vsubq_u8(bytes, vdupq_n_u8(48));
    uint8x16_t bad = vcgtq_u8(d, vdupq_n_u8(9));
    uint64_t bits =
        vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(bad), 4))[0];
    dot = n = fff_ctz(bits & (0x1111111111111111ULL ^ (uint64_t)(neg))) / 4;
  } else
    fff_stops(bytes, &d, neg, &dot, &n);
#elif defined(FFF_DETAIL_ASM)
  uint8x16_t d;
  int dot, second;
  fff_classify(bytes, &d, neg, &dot, &second);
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
#ifdef FFF_AVX512
#if !defined(__AVX512BW__) || !defined(__AVX512VL__)
#error "FFF_AVX512 requires AVX512BW and AVX512VL"
#endif
  if (full)
    bytes = _mm_loadu_si128((const __m128i *)(p));
  else
    bytes = _mm_maskz_loadu_epi8((__mmask16)((1u << len) - 1), p);
#else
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
#endif
#if defined(FFF_MASK)
  __m128i d = _mm_sub_epi8(bytes, _mm_set1_epi8(48));
  unsigned mask = (unsigned)_mm_movemask_epi8(_mm_cmpgt_epi8(
      _mm_add_epi8(bytes, _mm_set1_epi8(80)), _mm_set1_epi8(-119)));
  mask = (mask | 65536u) & ~(unsigned)neg;
  unsigned matches =
      (unsigned)_mm_movemask_epi8(_mm_cmpeq_epi8(bytes, _mm_set1_epi8(46)));
  int dot = fff_ctz(mask);
#ifdef FFF_FIRST_DOT
  int n = integer_only ? dot : (int)fff_ctz(mask & ~(matches & (0u - matches)));
#else
  int n = integer_only ? dot
                       : (int)fff_ctz((mask & ~matches) | (mask & (mask - 1)));
#endif
#elif defined(FFF_STOPS)
  __m128i d;
  int dot, n;
  fff_stops(bytes, &d, neg, &dot, &n);
  if (integer_only)
    n = dot;
#elif defined(FFF_DETAIL_ASM)
  __m128i d;
  int dot, second;
  fff_classify(bytes, &d, neg, &dot, &second);
#else
  __m128i d = _mm_sub_epi8(bytes, _mm_set1_epi8('0'));
  // Rotating the unsigned range by 128 maps digits to [-128,-119].
#ifdef FFF_AVX512
  unsigned mask = _mm_cmpgt_epu8_mask(d, _mm_set1_epi8(9));
#else
  __m128i biased = _mm_add_epi8(d, _mm_set1_epi8(-128));
  unsigned mask = (unsigned)(_mm_movemask_epi8(
      _mm_cmpgt_epi8(biased, _mm_set1_epi8(-119))));
#endif
  mask |= 1u << 16;
  const unsigned stride = 1;
#endif
#endif
#if !defined(FFF_STOPS) && !defined(FFF_MASK) && !defined(FFF_NIBBLE)
#ifndef FFF_DETAIL_ASM
  mask &= ~(uint64_t)(neg);
  int dot = fff_ctz(mask) / stride;
  int second = fff_ctz(mask & (mask - 1)) / stride;
#endif
  int n = dot;
  if (!integer_only && dot < 16 && (full || dot < len) && p[dot] == '.')
    n = second;
#endif
  if (dot <= neg)
    return fff_empty_prefix();
#if defined(__aarch64__)
#ifdef FFF_PLANES
  uint8x16_t control = vld1q_u8(fff_indices[neg][n][dot]);
#else
  const unsigned char *idx = fff_indices[0][n - neg][dot - neg];
  uint8x16_t control = vaddq_u8(vld1q_u8(idx), vdupq_n_u8(neg));
#endif
#ifdef FFF_DETAIL_ASM
  uint64_t m = fff_reduce(d, control);
#else
  uint8x16_t digits = vqtbl1q_u8(d, control);

  uint64_t m = fff_arm_digits(digits);
#endif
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
#ifdef FFF_DETAIL_ASM
  uint64_t m = fff_reduce(d, control);
#else
  __m128i digits = _mm_shuffle_epi8(d, control);

  __m128i pairs = _mm_maddubs_epi16(digits, _mm_set1_epi16(0x010a));
  __m128i groups = _mm_madd_epi16(pairs, _mm_set1_epi32(0x00010064));
  __m128i halves = _mm_madd_epi16(_mm_packs_epi32(groups, groups),
                                  _mm_set1_epi32(0x00012710));
  uint64_t m = (uint64_t)(_mm_cvtsi128_si32(halves)) * 100000000 +
               _mm_cvtsi128_si32(_mm_srli_si128(halves, 4));
#endif
#endif
  fff_prefix result = {m, n, dot};
  return result;
}
