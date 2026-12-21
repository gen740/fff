// GNU inline assembly for the prefix masks and decimal reduction.
#ifdef FFF_STOPS
FFF_INLINE void fff_stops(__m128i bytes, __m128i *d, bool neg, int *dot,
                          int *n) {
  __m128i bad, points;
  unsigned mask, matches, one;
  __asm__(
#if FFF_STOPS >= 7
      "vpcmpeqb %10,%8,%2\n"
      "vpaddb %9,%8,%1\n"
      "vpmovmskb %2,%4\n"
      "vpcmpgtb %11,%1,%1\n"
      "blsi %4,%5\n"
      "vpmovmskb %1,%3\n"
      "vpsubb %12,%8,%0\n"
      "orl $65536,%3\n"
      "andl %13,%3\n"
      "andn %3,%5,%4\n"
      "tzcnt %3,%6\n"
      "tzcnt %4,%7"
#else
      "vpaddb %9,%8,%1\n"
      "vpcmpeqb %10,%8,%2\n"
      "vpcmpgtb %11,%1,%1\n"
      "vpsubb %12,%8,%0\n"
      "vpmovmskb %1,%3\n"
      "vpmovmskb %2,%4\n"
      "orl $65536,%3\n"
      "andl %13,%3\n"
      "tzcnt %3,%6\n"
#if FFF_STOPS == 1
      "blsi %3,%5\n"
      "andl %4,%5\n"
      "xorl %5,%3\n"
#else
      "blsr %3,%5\n"
      "andn %3,%4,%3\n"
      "orl %5,%3\n"
#endif
      "tzcnt %3,%7"
#endif
      : "=&x"(*d), "=&x"(bad), "=&x"(points), "=&r"(mask), "=&r"(matches),
        "=&r"(one), "=&r"(*dot), "=&r"(*n)
      : "x"(bytes), "xm"(_mm_set1_epi8(80)), "xm"(_mm_set1_epi8(46)),
        "xm"(_mm_set1_epi8(-119)), "xm"(_mm_set1_epi8(48)),
        "r"(~(unsigned)(neg))
      : "cc");
}
#endif
#ifdef FFF_EXPERIMENTAL_ASM
#define FFF_DETAIL_ASM 1
FFF_INLINE void fff_classify(__m128i bytes, __m128i *digits, bool neg,
                             int *first, int *second) {
  __m128i bad;
  unsigned mask, next;
  // Independent adds from bytes so the fff_digit vector is off the mask path.
  __asm__("vpaddb %6, %5, %1\n"
          "vpsubb %7, %5, %0\n"
          "vpcmpgtb %8, %1, %1\n"
          "vpmovmskb %1, %2\n"
          "orl $65536, %2\n"
          "andl %9, %2\n"
          "blsr %2, %3\n"
          "tzcnt %2, %4\n"
          "tzcnt %3, %3"
          : "=&x"(*digits), "=&x"(bad), "=&r"(mask), "=&r"(next), "=&r"(*first)
          : "x"(bytes), "xm"(_mm_set1_epi8(80)), "xm"(_mm_set1_epi8(48)),
            "xm"(_mm_set1_epi8(-119)), "r"(~(unsigned)(neg))
          : "cc");
  *second = next;
}
FFF_INLINE uint64_t fff_reduce(__m128i d, __m128i control) {
  __m128i tmp;
  uint64_t hi, lo;
  __asm__("vpshufb %4, %3, %0\n"
          "vpmaddubsw %5, %0, %0\n"
          "vpmaddwd %6, %0, %0\n"
          "vpackssdw %0, %0, %0\n"
          "vpmaddwd %7, %0, %0\n"
          "vmovd %0, %k1\n"
          "vpextrd $1, %0, %k2\n"
          "imulq $100000000, %1, %1\n"
          "addq %1, %2"
          : "=&x"(tmp), "=&r"(hi), "=&r"(lo)
          : "x"(d), "x"(control), "xm"(_mm_set1_epi16(0x010a)),
            "xm"(_mm_set1_epi32(0x00010064)), "xm"(_mm_set1_epi32(0x00012710))
          : "cc");
  return lo;
}
#endif
#if defined(FFF_BLOCK64) && defined(__AVX2__)
FFF_INLINE bool fff_digits64(const char *p) {
  __m256i bias = _mm256_set1_epi8(80), limit = _mm256_set1_epi8(-119);
#ifdef FFF_BLOCK_ASM
  __m256i a, b;
  unsigned mask;
  __asm__("vpaddb %3,%5,%0\n"
          "vpaddb %4,%5,%1\n"
          "vpmaxsb %1,%0,%0\n"
          "vpcmpgtb %6,%0,%0\n"
          "vpmovmskb %0,%2"
          : "=&x"(a), "=&x"(b), "=r"(mask)
          : "m"(*(const unsigned char (*)[32])p),
            "m"(*(const unsigned char (*)[32])(p + 32)), "x"(bias), "x"(limit));
  return !mask;
#else
  __m256i a = _mm256_add_epi8(_mm256_loadu_si256((const __m256i *)p), bias);
  __m256i b =
      _mm256_add_epi8(_mm256_loadu_si256((const __m256i *)(p + 32)), bias);
  return !_mm256_movemask_epi8(_mm256_cmpgt_epi8(_mm256_max_epi8(a, b), limit));
#endif
}
#endif
