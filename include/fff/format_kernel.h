// Digit packing for the bounded floating-point block writer.
#if defined(FFF_HAS_VECTOR) && defined(__aarch64__)
FFF_FORCE FFF_INLINE uint8x16_t fff_pack_digits(uint16x4_t digits) {
#if defined(__GNUC__) && !defined(FFF_INTRINSICS) &&                           \
    ((defined(__APPLE__) && defined(__clang__)) || defined(FFF_ASM))
  // Keep the reciprocals and place values in one lane-addressable register.
  // h[0] / h[1] divide by 100 / 10. s[1] = 100*65536-1 and h[4] =
  // 10*256-1 pack the quotient and remainder in adjacent lanes.
  register uint8x16_t d __asm__("v0");
  register uint32x4_t q __asm__("v1");
  const uint16x8_t coeff = {5243, 3277, 65535, 99, 2559, 0, 0, 0};
  __asm__("umull %1.4s,%2.4h,%3.h[0]\n"
          "shll %0.4s,%2.4h,#16\n"
          "ushr %1.4s,%1.4s,#19\n"
          "mls %0.4s,%1.4s,%3.s[1]\n"
          "sqdmulh %1.8h,%0.8h,%3.h[1]\n"
          "shl %0.8h,%0.8h,#8\n"
          "mls %0.8h,%1.8h,%3.h[4]"
          : "=&w"(d), "=&w"(q)
          : "w"(digits), "x"(coeff));
#else
  uint32x4_t q = vshrq_n_u32(vmull_n_u16(digits, 5243), 19);
  uint16x8_t pairs =
      vreinterpretq_u16_u32(vmlsq_n_u32(vshll_n_u16(digits, 16), q, 6553599));
  uint16x8_t t =
      vreinterpretq_u16_s16(vqdmulhq_n_s16(vreinterpretq_s16_u16(pairs), 3277));
  uint8x16_t d =
      vreinterpretq_u8_u16(vmlsq_n_u16(vshlq_n_u16(pairs, 8), t, 2559));
#endif
  return d;
}
FFF_FORCE FFF_INLINE uint8x16_t
fff_insert_dot(uint8x16_t digits, const unsigned char (*mask)[16]) {
  return vqtbl1q_u8(digits, vld1q_u8(*mask));
}
#elif defined(FFF_HAS_VECTOR) && defined(__x86_64__) && defined(__SSSE3__)
FFF_FORCE FFF_INLINE __m128i fff_pack_digits(uint32_t u, uint32_t w,
                                             bool single, uint64_t *last) {
  __m128i g = single ? _mm_cvtsi32_si128((int)u) : _mm_set_epi32(0, 0, u, w);
  __m128i q = _mm_srli_epi16(_mm_mulhi_epu16(g, _mm_set1_epi16(5243)), 3);
  __m128i pairs = _mm_unpacklo_epi16(
      q, _mm_sub_epi16(g, _mm_mullo_epi16(q, _mm_set1_epi16(100))));
  __m128i t = _mm_mulhi_epu16(pairs, _mm_set1_epi16(6554));
  __m128i d = _mm_sub_epi16(_mm_slli_epi16(pairs, 8),
                            _mm_mullo_epi16(t, _mm_set1_epi16(2559)));
  *last =
      single ? _mm_cvtsi128_si64(d) : _mm_cvtsi128_si64(_mm_srli_si128(d, 8));
  return d;
}
FFF_FORCE FFF_INLINE __m128i fff_insert_dot(__m128i digits,
                                            const unsigned char (*mask)[16]) {
  return _mm_shuffle_epi8(digits, _mm_loadu_si128((const __m128i *)*mask));
}
#endif
