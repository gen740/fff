// Apple Silicon, decimal prefix and the shared long-digit scan.
// B marks non-digits (excluding a leading minus). D marks decimal points.
// Clear the lowest bit of D from B. If an earlier
// delimiter exists it still wins CTZ, and a second point still terminates.
// Compute D & -D in parallel with B. SHRN sets four bits per point, but
// the lowest bit already lines up with the corresponding bit of B.
// Issue the E/e test while the digit and point comparisons are in flight.
FFF_INLINE void fff_stops(uint8x16_t bytes, uint8x16_t *d, bool neg, int *dot,
                          int *n, bool *exponent) {
  uint8x16_t bad, points, ex;
  uint64_t bits;
  uint64_t mask, first, next;
  uint64_t matches, one;
  uint64_t keep = 0x1111111111111111ULL ^ (uint64_t)(neg);
  __asm__("cmeq %2.16b,%10.16b,%13.16b\n"
          "orr %8.16b,%10.16b,%15.16b\n"
          "sub %0.16b,%10.16b,%11.16b\n"
          "shrn %2.8b,%2.8h,#4\n"
          "cmeq %8.16b,%8.16b,%16.16b\n"
          "cmhi %1.16b,%0.16b,%12.16b\n"
          "fmov %4,%d2\n"
          "shrn %1.8b,%1.8h,#4\n"
          "shrn %8.8b,%8.8h,#4\n"
          "neg %5,%4\n"
          "fmov %3,%d1\n"
          "fmov %9,%d8\n"
          "and %5,%5,%4\n"
          "and %3,%3,%14\n"
          "bic %7,%3,%5\n"
          "rbit %6,%3\n"
          "rbit %7,%7\n"
          "clz %6,%6\n"
          "clz %7,%7"
          : "=&w"(*d), "=&w"(bad), "=&w"(points), "=&r"(mask), "=&r"(matches),
            "=&r"(one), "=&r"(first), "=&r"(next), "=&w"(ex), "=&r"(bits)
          : "w"(bytes), "w"(vdupq_n_u8(48)), "w"(vdupq_n_u8(9)),
            "w"(vdupq_n_u8(46)), "r"(keep), "w"(vdupq_n_u8(32)),
            "w"(vdupq_n_u8(101)));
  // Each stop occupies four bits. Test the marker in the same lane
  // without reloading p[n]. A full window (next == 64) never returns early.
  *exponent = (bits >> (next & 63)) & 1;
  *dot = (int)(first >> 2);
  *n = (int)(next >> 2);
}

// A partial block already holds the terminator. Retain the four comparison
// vectors so the first bad byte can be located without a second load.
FFF_INLINE unsigned fff_run64(const char *p) {
  uint8x16_t a, b, c, d;
  const uint8x16_t zero = vdupq_n_u8(48), nine = vdupq_n_u8(9);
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
  // Each pairwise sum merges two adjacent lanes, so encode each
  // source position as one bit before reducing sets of eight lanes.
  const uint8x16_t weights = {1, 2, 4, 8, 16, 32, 64, 128,
                              1, 2, 4, 8, 16, 32, 64, 128};
  uint8x16_t ab = vpaddq_u8(vandq_u8(a, weights), vandq_u8(b, weights));
  uint8x16_t cd = vpaddq_u8(vandq_u8(c, weights), vandq_u8(d, weights));
  uint8x16_t all = vpaddq_u8(ab, cd);
  return fff_ctz(vreinterpretq_u64_u8(vpaddq_u8(all, all))[0]);
}

// The caller has at least 128 bytes. Keep the next load address independent
// of the horizontal maximum. On a failed block fff_run64 locates the stop.
FFF_FORCE FFF_INLINE const char *fff_skip128(const char *p, const char *end) {
  unsigned v;
  __asm__(".p2align 6\n"
          "1:\n"
          "ldp q0,q1,[%[ptr],#0]\n"
          "ldp q2,q3,[%[ptr],#32]\n"
          "ldp q4,q5,[%[ptr],#64]\n"
          "ldp q6,q7,[%[ptr],#96]\n"
          "sub v0.16b,v0.16b,%[zero].16b\n"
          "sub v1.16b,v1.16b,%[zero].16b\n"
          "sub v2.16b,v2.16b,%[zero].16b\n"
          "sub v3.16b,v3.16b,%[zero].16b\n"
          "sub v4.16b,v4.16b,%[zero].16b\n"
          "sub v5.16b,v5.16b,%[zero].16b\n"
          "sub v6.16b,v6.16b,%[zero].16b\n"
          "sub v7.16b,v7.16b,%[zero].16b\n"
          "umax v0.16b,v0.16b,v1.16b\n"
          "umax v2.16b,v2.16b,v3.16b\n"
          "umax v4.16b,v4.16b,v5.16b\n"
          "umax v6.16b,v6.16b,v7.16b\n"
          "umax v0.16b,v0.16b,v2.16b\n"
          "umax v4.16b,v4.16b,v6.16b\n"
          "umax v0.16b,v0.16b,v4.16b\n"
          "umaxv b0,v0.16b\n"
          "fmov %w[val],s0\n"
          "cmp %w[val],#9\n"
          "b.hi 2f\n"
          "add %[ptr],%[ptr],#128\n"
          "cmp %[ptr],%[limit]\n"
          "b.ls 1b\n"
          "2:\n"
          : [ptr] "+&r"(p), [val] "=&r"(v)
          : [limit] "r"(end - 128), [zero] "w"(vdupq_n_u8(48))
          : "cc", "memory", "v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7");
  return p;
}
