// GNU inline assembly for the prefix masks and decimal reduction.
#ifdef FFF_STOPS
// B marks non-digits (excluding a leading minus). D marks decimal points.
// For schedules 7-13 clear the lowest bit of D from B. If an earlier
// delimiter exists it still wins CTZ, and a second point still terminates.
// Compute D & -D in parallel with B. SHRN sets four bits per point, but
// the lowest bit already lines up with the corresponding bit of B.
FFF_INLINE void fff_stops(uint8x16_t bytes, uint8x16_t *d, bool neg, int *dot,
                          int *n) {
  uint8x16_t bad, points;
  uint64_t mask, first, next;
#if FFF_STOPS >= 3 && FFF_STOPS <= 5
  // SHRN keeps alternating high and low nibbles. Encode a dot as 1
  // and any other stop as 15. Clearing the first set bit therefore
  // advances past exactly one dot, but stays in a terminator's lane.
  uint64_t keep = ~(uint64_t)(neg * 15u);
  __asm__(
#if FFF_STOPS == 4
      "cmeq %2.16b,%6.16b,%9.16b\n"
#endif
      "sub %0.16b,%6.16b,%7.16b\n"
#if FFF_STOPS != 4
      "cmeq %2.16b,%6.16b,%9.16b\n"
#endif
      "cmhi %1.16b,%0.16b,%8.16b\n"
#if FFF_STOPS == 5
      "and %2.16b,%2.16b,%10.16b\n"
      "bic %1.16b,%1.16b,%2.16b\n"
#else
      "bit %1.16b,%10.16b,%2.16b\n"
#endif
      "shrn %1.8b,%1.8h,#4\n"
      "fmov %3,%d1\n"
      "and %3,%3,%11\n"
      "sub %5,%3,#1\n"
      "rbit %4,%3\n"
      "and %5,%3,%5\n"
      "clz %4,%4\n"
      "rbit %5,%5\n"
      "clz %5,%5"
      : "=&w"(*d), "=&w"(bad), "=&w"(points), "=&r"(mask), "=&r"(first),
        "=&r"(next)
      : "w"(bytes), "w"(vdupq_n_u8(48)), "w"(vdupq_n_u8(9)),
        "w"(vdupq_n_u8(46)), "w"(vdupq_n_u8(FFF_STOPS == 5 ? 238 : 17)),
        "r"(keep));
#else
  uint64_t matches, one;
  uint64_t keep = 0x1111111111111111ULL ^ (uint64_t)(neg);
  __asm__(
#ifdef FFF_ARM_ORDER
#include FFF_ARM_ORDER
#else
#if FFF_STOPS >= 7
      "cmeq %2.16b,%8.16b,%11.16b\n"
      "sub %0.16b,%8.16b,%9.16b\n"
      "shrn %2.8b,%2.8h,#4\n"
      "cmhi %1.16b,%0.16b,%10.16b\n"
      "fmov %4,%d2\n"
      "shrn %1.8b,%1.8h,#4\n"
#if FFF_STOPS <= 9
      "and %4,%4,#0x1111111111111111\n"
#elif FFF_STOPS == 10 || FFF_STOPS == 12
      "neg %5,%4\n"
#else
      "sub %5,%4,#1\n"
#endif
      "fmov %3,%d1\n"
#if FFF_STOPS == 10
      "and %5,%5,%4\n"
      "and %3,%3,%12\n"
      "bic %7,%3,%5\n"
      "rbit %6,%3\n"
#elif FFF_STOPS == 11
      "orn %5,%5,%4\n"
      "and %3,%3,%12\n"
      "and %7,%3,%5\n"
      "rbit %6,%3\n"
#elif FFF_STOPS >= 12
#if FFF_STOPS == 12
      "and %5,%5,%4\n"
      "bic %5,%12,%5\n"
#else
      "orn %5,%5,%4\n"
      "and %5,%12,%5\n"
#endif
      "and %7,%3,%5\n"
      "and %3,%3,%12\n"
      "rbit %6,%3\n"
#elif FFF_STOPS == 7
      "neg %5,%4\n"
      "and %3,%3,%12\n"
      "and %5,%5,%4\n"
      "rbit %6,%3\n"
      "bic %7,%3,%5\n"
#elif FFF_STOPS == 8
      "sub %5,%4,#1\n"
      "and %3,%3,%12\n"
      "orn %5,%5,%4\n"
      "rbit %6,%3\n"
      "and %7,%3,%5\n"
#else
      "sub %5,%4,#1\n"
      "and %3,%3,%12\n"
      "and %5,%5,%4\n"
      "bic %7,%3,%4\n"
      "rbit %6,%3\n"
      "orr %7,%7,%5\n"
#endif
#else
      "sub %0.16b,%8.16b,%9.16b\n"
      "cmhi %1.16b,%0.16b,%10.16b\n"
      "cmeq %2.16b,%8.16b,%11.16b\n"
      "shrn %1.8b,%1.8h,#4\n"
      "shrn %2.8b,%2.8h,#4\n"
      "fmov %3,%d1\n"
      "fmov %4,%d2\n"
      "and %3,%3,%12\n"
#if FFF_STOPS == 1
      "neg %5,%3\n"
      "and %5,%5,%3\n"
      "and %5,%5,%4\n"
      "eor %7,%3,%5\n"
#else
#if FFF_STOPS == 6
      "rbit %6,%3\n"
      "sub %5,%3,#1\n"
      "orn %5,%5,%4\n"
      "and %7,%3,%5\n"
#else
      "sub %5,%3,#1\n"
      // Retain all non-digits except the first when that one is a dot.
      "bic %7,%3,%4\n"
      "and %5,%3,%5\n"
      "orr %7,%7,%5\n"
#endif
#endif
#if FFF_STOPS != 6
      "rbit %6,%3\n"
#endif
#endif
      "rbit %7,%7\n"
      "clz %6,%6\n"
      "clz %7,%7"
#endif
      : "=&w"(*d), "=&w"(bad), "=&w"(points), "=&r"(mask), "=&r"(matches),
        "=&r"(one), "=&r"(first), "=&r"(next)
      : "w"(bytes), "w"(vdupq_n_u8(48)), "w"(vdupq_n_u8(9)),
        "w"(vdupq_n_u8(46)), "r"(keep));
#endif
  *dot = (int)(first >> 2);
  *n = (int)(next >> 2);
}
#endif
#ifdef FFF_EXPERIMENTAL_ASM
#define FFF_DETAIL_ASM 1
FFF_INLINE void fff_classify(uint8x16_t bytes, uint8x16_t *digits, bool neg,
                             int *first, int *second) {
  uint8x16_t bad;
  uint64_t mask, next;
  uint64_t a, b;
  // Clear the sign lane while the vector comparison is in flight. Resolve
  // both stops before testing for a point to hide the second CLZ latency.
  uint64_t keep = 0x1111111111111111ULL ^ (uint64_t)(neg);
  __asm__("sub %0.16b, %6.16b, %7.16b\n"
          "cmhi %1.16b, %0.16b, %8.16b\n"
          "shrn %1.8b, %1.8h, #4\n"
          "fmov %2, %d1\n"
          "and %2, %2, %9\n"
          "sub %3, %2, #1\n"
          "and %3, %3, %2\n"
          "rbit %4, %2\n"
          "rbit %5, %3\n"
          "clz %4, %4\n"
          "clz %5, %5"
          : "=&w"(*digits), "=&w"(bad), "=&r"(mask), "=&r"(next), "=&r"(a),
            "=&r"(b)
          : "w"(bytes), "w"(vdupq_n_u8(48)), "w"(vdupq_n_u8(9)), "r"(keep));
  *first = a >> 2;
  *second = b >> 2;
}
FFF_INLINE uint64_t fff_reduce(uint8x16_t d, uint8x16_t control) {
  uint8x16_t tmp;
  uint32x4_t groups;
  uint64_t hi, lo;
  const uint32x4_t weights = {10000, 1, 10000, 1};
  __asm__("tbl %0.16b, {%4.16b}, %5.16b\n"
          "movi %1.4s, #0\n"
          "mul %0.16b, %0.16b, %6.16b\n"
          "udot %1.4s, %0.16b, %7.16b\n"
          "mul %1.4s, %1.4s, %8.4s\n"
          "uaddlp %1.2d, %1.4s\n"
          "fmov %2, %d1\n"
          "umov %3, %1.d[1]\n"
          "madd %3, %2, %9, %3"
          : "=&w"(tmp), "=&w"(groups), "=&r"(hi), "=&r"(lo)
          : "w"(d), "w"(control), "w"(vdupq_n_u16(0x010a)),
            "w"(vdupq_n_u32(0x01016464)), "w"(weights),
            "r"((uint64_t)(100000000)));
  return lo;
}
#endif
#ifdef FFF_BLOCK64
FFF_INLINE bool fff_digits64(const char *p) {
  const uint8_t *s = (const uint8_t *)p;
  uint8x16_t z = vdupq_n_u8(48);
#ifdef FFF_BLOCK_ASM
  uint8x16_t a, b, c, d;
  unsigned largest;
  __asm__("ldp %q0,%q1,[%6]\n"
          "ldp %q2,%q3,[%6,#32]\n"
          "sub %0.16b,%0.16b,%5.16b\n"
          "sub %1.16b,%1.16b,%5.16b\n"
          "sub %2.16b,%2.16b,%5.16b\n"
          "sub %3.16b,%3.16b,%5.16b\n"
          "umax %0.16b,%0.16b,%1.16b\n"
          "umax %2.16b,%2.16b,%3.16b\n"
          "umax %0.16b,%0.16b,%2.16b\n"
          "umaxv %b0,%0.16b\n"
          "umov %w4,%0.b[0]"
          : "=&w"(a), "=&w"(b), "=&w"(c), "=&w"(d), "=r"(largest)
          : "w"(z), "r"(s), "m"(*(const unsigned char (*)[64])s));
  return largest <= 9;
#else
  uint8x16_t a = vsubq_u8(vld1q_u8(s), z), b = vsubq_u8(vld1q_u8(s + 16), z);
  uint8x16_t c = vsubq_u8(vld1q_u8(s + 32), z),
             d = vsubq_u8(vld1q_u8(s + 48), z);
  return vmaxvq_u8(vmaxq_u8(vmaxq_u8(a, b), vmaxq_u8(c, d))) <= 9;
#endif
}
#endif

#ifdef FFF_RUN64
// A partial block already holds the terminator. Retain the four comparison
// vectors so the first bad byte can be located without a second load.
FFF_INLINE unsigned fff_run64(const char *p) {
  uint8x16_t a, b, c, d;
  const uint8x16_t zero = vdupq_n_u8(48), nine = vdupq_n_u8(9);
#if FFF_RUN64 == 4
  const uint8_t *s = (const uint8_t *)p;
  a = vsubq_u8(vld1q_u8(s), zero);
  b = vsubq_u8(vld1q_u8(s + 16), zero);
  c = vsubq_u8(vld1q_u8(s + 32), zero);
  d = vsubq_u8(vld1q_u8(s + 48), zero);
  if (vmaxvq_u8(vmaxq_u8(vmaxq_u8(a, b), vmaxq_u8(c, d))) <= 9)
    return 64;
  a = vcgtq_u8(a, nine);
  b = vcgtq_u8(b, nine);
  c = vcgtq_u8(c, nine);
  d = vcgtq_u8(d, nine);
#elif FFF_RUN64 == 1
  const uint8_t *s = (const uint8_t *)p;
  a = vcgtq_u8(vsubq_u8(vld1q_u8(s), zero), nine);
  b = vcgtq_u8(vsubq_u8(vld1q_u8(s + 16), zero), nine);
  c = vcgtq_u8(vsubq_u8(vld1q_u8(s + 32), zero), nine);
  d = vcgtq_u8(vsubq_u8(vld1q_u8(s + 48), zero), nine);
  if (!vmaxvq_u8(vorrq_u8(vorrq_u8(a, b), vorrq_u8(c, d))))
    return 64;
#else
  uint8x16_t x, y;
  unsigned any;
  __asm__("ldp %q0,%q1,[%7]\n"
          "ldp %q2,%q3,[%7,#32]\n"
          "sub %0.16b,%0.16b,%8.16b\n"
          "sub %1.16b,%1.16b,%8.16b\n"
          "sub %2.16b,%2.16b,%8.16b\n"
          "sub %3.16b,%3.16b,%8.16b\n"
#if FFF_RUN64 == 2
          "cmhi %0.16b,%0.16b,%9.16b\n"
          "cmhi %1.16b,%1.16b,%9.16b\n"
          "cmhi %2.16b,%2.16b,%9.16b\n"
          "cmhi %3.16b,%3.16b,%9.16b\n"
          "orr %4.16b,%0.16b,%1.16b\n"
          "orr %5.16b,%2.16b,%3.16b\n"
          "orr %4.16b,%4.16b,%5.16b\n"
#else
          "umax %4.16b,%0.16b,%1.16b\n"
          "umax %5.16b,%2.16b,%3.16b\n"
          "umax %4.16b,%4.16b,%5.16b\n"
#endif
          "umaxv %b4,%4.16b\n"
          "umov %w6,%4.b[0]"
          : "=&w"(a), "=&w"(b), "=&w"(c), "=&w"(d), "=&w"(x), "=&w"(y),
            "=r"(any)
          : "r"(p), "w"(zero), "w"(nine), "m"(*(const unsigned char (*)[64])p));
#if FFF_RUN64 == 2
  if (!any)
    return 64;
#else
  if (any <= 9)
    return 64;
  a = vcgtq_u8(a, nine);
  b = vcgtq_u8(b, nine);
  c = vcgtq_u8(c, nine);
  d = vcgtq_u8(d, nine);
#endif
#endif
  // Each pairwise sum merges two adjacent lanes, so encode each
  // source position as one bit before reducing sets of eight lanes.
  const uint8x16_t weights = {1, 2, 4, 8, 16, 32, 64, 128,
                              1, 2, 4, 8, 16, 32, 64, 128};
  uint8x16_t ab = vpaddq_u8(vandq_u8(a, weights), vandq_u8(b, weights));
  uint8x16_t cd = vpaddq_u8(vandq_u8(c, weights), vandq_u8(d, weights));
  uint8x16_t all = vpaddq_u8(ab, cd);
  return fff_ctz(vreinterpretq_u64_u8(vpaddq_u8(all, all))[0]);
}
#endif
