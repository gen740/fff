// At least 16 bytes are readable. Preserve m, n and point on a miss so
// exponents and long inputs can continue directly at the first unparsed byte.
#if defined(__aarch64__) && defined(__ARM_FEATURE_DOTPROD)
FFF_FORCE FFF_INLINE bool fff_chain(const char *p, bool neg, fff_prefix *h,
                                    double *out) {
  const uint32x4_t weights = {10000, 1, 10000, 1};
  uint64_t m, n, dot, ok, tmp, fp, mask;
  uint8x16_t d, bad, points, groups;
  double value;
  __asm__(
      "ldr %q[d], [%[p]]\n"
      "mrs %[fp],fpcr\n"
      "cmeq %[points].16b,%[d].16b,%[period].16b\n"
      "sub %[d].16b,%[d].16b,%[zero].16b\n"
      "shrn %[points].8b,%[points].8h,#4\n"
      "cmhi %[bad].16b,%[d].16b,%[nine].16b\n"
      "fmov %[tmp],%d[points]\n"
      "shrn %[bad].8b,%[bad].8h,#4\n"
      "neg %[n],%[tmp]\n"
      "fmov %[mask],%d[bad]\n"
      "and %[tmp],%[tmp],%[n]\n"
      "and %[mask],%[mask],%[keep]\n"
      "bic %[n],%[mask],%[tmp]\n"
      "rbit %[dot],%[mask]\n"
      "rbit %[n],%[n]\n"
      "clz %[dot],%[dot]\n"
      "clz %[n],%[n]\n"
      "lsr %[dot],%[dot],#2\n"
      "lsr %[n],%[n],#2\n"
      "cmp %[dot],%[neg]\n"
      "b.ls 8f\n"
      "add %[tmp],%[n],%[n],lsl #4\n"
      "add %[tmp],%[tmp],%[dot]\n"
      "ldr %q[points],[%[table],%[tmp],lsl #4]\n"
#if FFF_CHAIN >= 2
      "and %[ok],%[n],#15\n"
      "ldrb %w[ok],[%[p],%[ok]]\n"
#endif
      "subs %[tmp],%[n],%[dot]\n"
      "cset %[mask],ne\n"
      "sub %[tmp],%[tmp],%[mask]\n"
      "ldr %d[bad],[%[scale],%[tmp],lsl #3]\n"
      "movi %[groups].4s,#0\n"
      "tbl %[d].16b,{%[d].16b},%[points].16b\n"
      "mul %[d].16b,%[d].16b,%[ten].16b\n"
      "udot %[groups].4s,%[d].16b,%[hundred].16b\n"
      "mul %[groups].4s,%[groups].4s,%[weights].4s\n"
      "uaddlp %[groups].2d,%[groups].4s\n"
      "fmov %[tmp],%d[groups]\n"
      "umov %[m],%[groups].d[1]\n"
      "madd %[m],%[tmp],%[base],%[m]\n"
#if FFF_CHAIN >= 2
      "orr %w[ok],%w[ok],#32\n"
      "tst %[fp],#0xc00000\n"
      "ccmp %[n],#16,#4,eq\n"
      "mov %w[tmp],#101\n"
      "ccmp %w[ok],%w[tmp],#4,ne\n"
      "b.eq 9f\n"
#else
      "cmp %[n],#16\n"
      "b.eq 9f\n"
      "ldrb %w[tmp],[%[p],%[n]]\n"
      "tst %[fp],#0xc00000\n"
      "b.ne 9f\n"
      "orr %w[tmp],%w[tmp],#32\n"
      "cmp %w[tmp],#101\n"
      "b.eq 9f\n"
#endif
#if FFF_CHAIN == 3
      "ucvtf %d[d],%[m]\n"
      "lsl %[tmp],%[neg],#63\n"
      "fmov %d[points],%[tmp]\n"
      "eor %[d].8b,%[d].8b,%[points].8b\n"
#else
      "cmp %[neg],#0\n"
      "ucvtf %d[d],%[m]\n"
      "fneg %d[points],%d[d]\n"
      "fcsel %d[d],%d[d],%d[points],eq\n"
#endif
      "fdiv %d[v],%d[d],%d[bad]\n"
      "mov %[ok],#1\n"
      "b 0f\n"
      "8: mov %[m],xzr\n"
      "mov %[n],xzr\n"
      "mov %[dot],xzr\n"
      "9: mov %[ok],xzr\n"
      "0:"
      : [d] "=&w"(d), [bad] "=&w"(bad), [points] "=&w"(points),
        [groups] "=&w"(groups), [m] "=&r"(m), [n] "=&r"(n), [dot] "=&r"(dot),
        [ok] "=&r"(ok), [v] "=&w"(value), [tmp] "=&r"(tmp), [fp] "=&r"(fp),
        [mask] "=&r"(mask)
      : [p] "r"(p),
        "m"(*(const unsigned char (*)[16])p), [neg] "r"((uint64_t)neg),
        [keep] "r"(0x1111111111111111ULL ^ neg), [zero] "w"(vdupq_n_u8(48)),
        [period] "w"(vdupq_n_u8(46)), [nine] "w"(vdupq_n_u8(9)),
        [table] "r"(fff_indices[neg]), [scale] "r"(fff_decimal_powers),
        [ten] "w"(vdupq_n_u16(0x010a)), [hundred] "w"(vdupq_n_u32(0x01016464)),
        [weights] "w"(weights), [base] "r"((uint64_t)100000000)
      : "cc");
  h->m = m;
  h->point = (int)dot;
  h->n = (int)n;
  if (ok)
    *out = value;
  return ok != 0;
}
#else
#error "FFF_CHAIN requires AArch64 dot product"
#endif
