// Installed only into the temporary header tree in bench/format_regs.sh.
#if defined(FFF_WRITE_TRIAL)
// Register-allocation experiments for the block writer.
// Bit 0 selects named outputs, bit 1 folds the shuffle mask address,
// bit 2 uses a high multiply, bit 4 packs constants by lane on NEON
// or folds memory sources on AVX2. Bits 3 and 5 choose high or zero registers.
#if !defined(FFF_HAS_VECTOR) || !defined(__GNUC__) ||                          \
    defined(FFF_INTRINSICS) || (!defined(__aarch64__) && !defined(__AVX2__))
#error "The writer experiment requires GNU assembly with NEON or AVX2"
#endif
#if FFF_WRITE_TRIAL & 1
#if FFF_WRITE_TRIAL & 32
#define FFF_WR_D "0"
#define FFF_WR_Q "1"
#define FFF_WR_T "2"
#elif FFF_WRITE_TRIAL & 8
#define FFF_WR_D "12"
#define FFF_WR_Q "13"
#define FFF_WR_T "14"
#else
#define FFF_WR_D "1"
#define FFF_WR_Q "2"
#define FFF_WR_T "3"
#endif
#define FFF_WR_REG(type, var, num) register type var __asm__(FFF_WR_PREFIX num)
#else
#define FFF_WR_REG(type, var, num) type var
#endif
#if defined(__aarch64__)
#define FFF_WR_PREFIX "v"
FFF_FORCE FFF_INLINE uint8x16_t fff_trial_pack(uint16x4_t groups) {
  FFF_WR_REG(uint8x16_t, d, FFF_WR_D);
  FFF_WR_REG(uint32x4_t, q, FFF_WR_Q);
#if FFF_WRITE_TRIAL & 16
  // All four reciprocals and place values fit in one NEON register.
  // Halfword lane addressing can only use v0..v15 (constraint x).
  const uint16x8_t coeff = {5243, 3277, 65535, 99, 2559, 0, 0, 0};
  __asm__("umull %1.4s,%2.4h,%3.h[0]\n"
          "shll %0.4s,%2.4h,#16\n"
          "ushr %1.4s,%1.4s,#19\n"
          "mls %0.4s,%1.4s,%3.s[1]\n"
          "sqdmulh %1.8h,%0.8h,%3.h[1]\n"
          "shl %0.8h,%0.8h,#8\n"
          "mls %0.8h,%1.8h,%3.h[4]"
          : "=&w"(d), "=&w"(q)
          : "w"(groups), "x"(coeff));
#else
  FFF_WR_REG(uint16x8_t, t, FFF_WR_T);
  __asm__("umull %1.4s,%3.4h,%4.4h\n"
          "shll %0.4s,%3.4h,#16\n"
          "ushr %1.4s,%1.4s,#19\n"
          "mls %0.4s,%1.4s,%5.4s\n"
#if FFF_WRITE_TRIAL & 4
          "sqdmulh %2.8h,%0.8h,%6.8h\n"
#else
          "mul %2.8h,%0.8h,%6.8h\n"
          "ushr %2.8h,%2.8h,#11\n"
#endif
          "shl %0.8h,%0.8h,#8\n"
          "mls %0.8h,%2.8h,%7.8h"
          : "=&w"(d), "=&w"(q), "=&w"(t)
          : "w"(groups), "w"(vdup_n_u16(5243)), "w"(vdupq_n_u32(6553599)),
            "w"(vdupq_n_u16(FFF_WRITE_TRIAL & 4 ? 3277 : 205)),
            "w"(vdupq_n_u16(2559)));
#endif
  return d;
}
FFF_FORCE FFF_INLINE uint8x16_t fff_trial_dot(uint8x16_t digits,
                                              const unsigned char (*mask)[16]) {
  FFF_WR_REG(uint8x16_t, out, FFF_WR_D);
  FFF_WR_REG(uint8x16_t, idx, FFF_WR_Q);
#if FFF_WRITE_TRIAL & 2
  __asm__("ldr %q1,%3\ntbl %0.16b,{%2.16b},%1.16b"
          : "=w"(out), "=&w"(idx)
          : "w"(digits), "m"(*mask));
#else
  __asm__("ldr %q1,[%3]\ntbl %0.16b,{%2.16b},%1.16b"
          : "=w"(out), "=&w"(idx)
          : "w"(digits), "r"(mask), "m"(*mask));
#endif
  return out;
}
#else
#define FFF_WR_PREFIX "xmm"
FFF_FORCE FFF_INLINE __m128i fff_trial_pack(__m128i groups) {
#if FFF_WRITE_TRIAL & 16
  static const uint16_t c[4][8] = {
      {5243, 5243, 5243, 5243, 5243, 5243, 5243, 5243},
      {100, 100, 100, 100, 100, 100, 100, 100},
      {6554, 6554, 6554, 6554, 6554, 6554, 6554, 6554},
      {2559, 2559, 2559, 2559, 2559, 2559, 2559, 2559}};
#endif
  FFF_WR_REG(__m128i, d, FFF_WR_D);
  FFF_WR_REG(__m128i, q, FFF_WR_Q);
  FFF_WR_REG(__m128i, t, FFF_WR_T);
  __asm__("vpmulhuw %4,%3,%1\n"
          "vpsrlw $3,%1,%1\n"
          "vpmullw %5,%1,%2\n"
          "vpsubw %2,%3,%2\n"
          "vpunpcklwd %2,%1,%0\n"
#if FFF_WRITE_TRIAL & 4
          "vpmulhuw %6,%0,%2\n"
#else
          "vpmullw %6,%0,%2\n"
          "vpsrlw $11,%2,%2\n"
#endif
          "vpsllw $8,%0,%0\n"
          "vpmullw %7,%2,%2\n"
          "vpsubw %2,%0,%0"
          : "=&x"(d), "=&x"(q), "=&x"(t)
#if FFF_WRITE_TRIAL & 16
          : "x"(groups), "m"(c[0]), "m"(c[1]), "m"(c[2]), "m"(c[3]));
#else
          : "x"(groups), "x"(_mm_set1_epi16(5243)), "x"(_mm_set1_epi16(100)),
            "x"(_mm_set1_epi16(FFF_WRITE_TRIAL & 4 ? 6554 : 205)),
            "x"(_mm_set1_epi16(2559)));
#endif
  return d;
}
FFF_FORCE FFF_INLINE __m128i fff_trial_dot(__m128i digits,
                                           const unsigned char (*mask)[16]) {
  FFF_WR_REG(__m128i, out, FFF_WR_D);
#if FFF_WRITE_TRIAL & 2
  __asm__("vpshufb %2,%1,%0" : "=x"(out) : "x"(digits), "m"(*mask));
#else
  __asm__("vpshufb (%2),%1,%0"
          : "=x"(out)
          : "x"(digits), "r"(mask), "m"(*mask));
#endif
  return out;
}
#endif
#undef FFF_WR_REG
#undef FFF_WR_PREFIX
#undef FFF_WR_D
#undef FFF_WR_Q
#undef FFF_WR_T
#endif
#if defined(__aarch64__)
FFF_FORCE FFF_INLINE uint8x16_t fff_pack_digits(uint16x4_t digits) {
#if defined(FFF_WRITE_TRIAL)
  uint8x16_t d = fff_trial_pack(digits);
#else
  uint32x4_t q = vshrq_n_u32(vmull_n_u16(digits, 5243), 19);
  uint16x8_t pairs =
      vreinterpretq_u16_u32(vmlsq_n_u32(vshll_n_u16(digits, 16), q, 6553599));
#if defined(FFF_WRITE_MULHI)
  uint16x8_t t =
      vreinterpretq_u16_s16(vqdmulhq_n_s16(vreinterpretq_s16_u16(pairs), 3277));
#else
  uint16x8_t t = vshrq_n_u16(vmulq_n_u16(pairs, 205), 11);
#endif
  uint8x16_t d =
      vreinterpretq_u8_u16(vmlsq_n_u16(vshlq_n_u16(pairs, 8), t, 2559));
#endif

  return d;
}
FFF_FORCE FFF_INLINE uint8x16_t
fff_insert_dot(uint8x16_t digits, const unsigned char (*mask)[16]) {
#if defined(FFF_WRITE_TRIAL) && !defined(FFF_WRITE_TBL)
  return fff_trial_dot(digits, mask);
#else
  return vqtbl1q_u8(digits, vld1q_u8(*mask));
#endif
}
#else
FFF_FORCE FFF_INLINE __m128i fff_pack_digits(uint32_t u, uint32_t w,
                                             bool single, uint64_t *last) {
#if defined(FFF_WRITE_LOW)
  __m128i g = single ? _mm_cvtsi32_si128((int)u) : _mm_set_epi32(0, 0, u, w);
#else
  __m128i g = _mm_set_epi32(0, 0, u, w);
#endif
#if defined(FFF_WRITE_TRIAL)
  __m128i d = fff_trial_pack(g);
#else
  __m128i q = _mm_srli_epi16(_mm_mulhi_epu16(g, _mm_set1_epi16(5243)), 3);
  __m128i pairs = _mm_unpacklo_epi16(
      q, _mm_sub_epi16(g, _mm_mullo_epi16(q, _mm_set1_epi16(100))));
#if defined(FFF_WRITE_MULHI)
  __m128i t = _mm_mulhi_epu16(pairs, _mm_set1_epi16(6554));
#else
  __m128i t = _mm_srli_epi16(_mm_mullo_epi16(pairs, _mm_set1_epi16(205)), 11);
#endif
  __m128i d = _mm_sub_epi16(_mm_slli_epi16(pairs, 8),
                            _mm_mullo_epi16(t, _mm_set1_epi16(2559)));
#endif

  *last = _mm_cvtsi128_si64(_mm_srli_si128(d, 8));
#if defined(FFF_WRITE_LOW)
  if (single)
    *last = _mm_cvtsi128_si64(d);
#endif
  return d;
}
FFF_FORCE FFF_INLINE __m128i fff_insert_dot(__m128i digits,
                                            const unsigned char (*mask)[16]) {
#if defined(FFF_WRITE_TRIAL) && !defined(FFF_WRITE_TBL)
  return fff_trial_dot(digits, mask);
#else
  return _mm_shuffle_epi8(digits, _mm_loadu_si128((const __m128i *)*mask));
#endif
}
#endif
