// Shared bounded C11 / C++20 writers. No terminator, allocation or locale.
FFF_DATA char fff_pairs[] = "0001020304050607080910111213141516171819"
                            "2021222324252627282930313233343536373839"
                            "4041424344454647484950515253545556575859"
                            "6061626364656667686970717273747576777879"
                            "8081828384858687888990919293949596979899";

FFF_DATA uint64_t fff_places[] = {1,
                                  10,
                                  100,
                                  1000,
                                  10000,
                                  100000,
                                  1000000,
                                  10000000,
                                  100000000,
                                  1000000000,
                                  10000000000ULL,
                                  100000000000ULL,
                                  1000000000000ULL,
                                  10000000000000ULL,
                                  100000000000000ULL,
                                  1000000000000000ULL,
                                  10000000000000000ULL,
                                  100000000000000000ULL,
                                  1000000000000000000ULL,
                                  10000000000000000000ULL};

FFF_CX unsigned fff_width(uint64_t x) {
  unsigned top = (unsigned)(63 - fff_clz(x | 1));
  unsigned k = (top * 1233) >> 12;
  return k + 1 + (x >= fff_places[k + 1]);
}
FFF_CX void fff_write_two(char *p, unsigned x) {
  p[0] = fff_pairs[2 * x];
  p[1] = fff_pairs[2 * x + 1];
}
FFF_CX void fff_write_four(char *p, unsigned v) {
  fff_write_two(p, v / 100);
  fff_write_two(p + 2, v % 100);
}
FFF_CX void fff_write_eight(char *p, unsigned v) {
  fff_write_four(p, v / 10000);
  fff_write_four(p + 4, v % 10000);
}
FFF_CX void fff_decimal_chars(char *end, uint64_t x, unsigned n) {
  if (n > 8) {
    end -= 8;
    fff_write_eight(end, (unsigned)(x % 100000000));
    x /= 100000000;
    n -= 8;
    if (n > 8) {
      end -= 8;
      fff_write_eight(end, (unsigned)(x % 100000000));
      x /= 100000000;
      n -= 8;
    }
  }
  unsigned v = (unsigned)x;
  if (n > 4) {
    end -= 4;
    fff_write_four(end, v % 10000);
    v /= 10000;
    n -= 4;
  }
  if (n > 2) {
    end -= 2;
    fff_write_two(end, v % 100);
    v /= 100;
    n -= 2;
  }
  if (n == 1)
    end[-1] = (char)('0' + v);
  else
    fff_write_two(end - 2, v);
}
FFF_CX fff_to_result fff_written(char *p, int ec) {
  fff_to_result r = {p, ec};
  return r;
}

#if FFF_LITTLE
// Keep both copy sizes constant even in unoptimized freestanding builds.
FFF_FORCE FFF_INLINE void fff_copy_digits(char *dst, const void *src,
                                          bool single) {
  if (single)
    FFF_COPY(dst, src, 8);
  else
    FFF_COPY(dst, src, 16);
}

// The digits are binary bytes. Count trailing zeros before adding ASCII.
FFF_INLINE int fff_used_bytes(uint64_t x) { return (71 - fff_clz(x)) / 8; }

#include "../tables/format_quads.inc"
FFF_FORCE FFF_INLINE uint64_t fff_eightq(uint32_t x) {
  return fff_quad[x / 10000] | ((uint64_t)fff_quad[x % 10000] << 32);
}
// Compute the four groups from independent quotients. The low 32 bits
// suffice for each subtraction because every remainder is below 10000.
FFF_FORCE FFF_INLINE int fff_digit_block(uint64_t *words, uint64_t v,
                                         bool single) {
  uint64_t a = 0, b;
  if (single) {
    b = fff_eightq((uint32_t)v);
  } else {
#ifdef FFF_APPLE_DIGITS
    // Load all three reciprocals together. Materializing each one
    // with MOV/MOVK costs twelve instructions in the inner loop.
    uint64_t c1, c2, c3;
    __asm__("ldp %0, %1, [%3]\nldr %2, [%3, #16]"
            : "=&r"(c1), "=&r"(c2), "=r"(c3)
            : "r"(fff_divisors), "m"(fff_divisors));
    uint32_t q1 = (uint32_t)(fff_high_product(v, c1) >> 2);
    uint32_t q2 = (uint32_t)(fff_high_product(v, c2) >> 14);
    uint32_t q3 = (uint32_t)(fff_high_product(v, c3) >> 30);
#else
    uint32_t q1 = (uint32_t)(v / 10000);
    uint32_t q2 = (uint32_t)(v / 100000000);
    uint32_t q3 = (uint32_t)(v / 1000000000000ULL);
#endif
    a = fff_quad[q3] | ((uint64_t)fff_quad[q2 - q3 * 10000] << 32);
    b = fff_quad[q1 - q2 * 10000] |
        ((uint64_t)fff_quad[(uint32_t)v - q1 * 10000] << 32);
  }
  words[0] = (single ? b : a) | 0x3030303030303030ULL;
  words[1] = b | 0x3030303030303030ULL;
  if (single)
    return fff_used_bytes(b);
  return fff_used_bytes(b ? b : a) + 8 * (b != 0);
}

// Redirect a store that would cross the result boundary to a local word.
// LLVM can expand independent pointer selects into unpredictable
// branches on x86. CMOV is part of the x86-64 baseline.
FFF_FORCE FFF_INLINE char *fff_slot(char *p, char *dummy, int n, int need) {
#ifdef FFF_WRITE_CMOV
  __asm__("cmp{l %k3,%k2| %k2,%k3}\ncmovge{q %1,%0| %0,%1}"
          : "+r"(dummy)
          : "r"(p), "r"(n), "ri"(need)
          : "cc");
  return dummy;
#else
  char *q = n >= need ? p : dummy;
#if defined(__GNUC__) && !defined(FFF_PURE_C) && !defined(FFF_INTRINSICS) &&   \
    !defined(FFF_DISABLE_SIMD) && !defined(FFF_PORTABLE)
  // Keep the pointer selection visible even if the local store is dead.
  __asm__("" : "+r"(q));
#endif
  return q;
#endif
}
// The low three bits of n describe the leading remainder before the
// full blocks of eight. For n >= 2 write a pair at offset 1 when
// n mod 4 is 3, otherwise at 0. A four-byte store starts at
// n mod 4. Overlapping bytes are identical or covered by a later block.
FFF_FORCE FFF_INLINE void fff_tiny(char *p, uint64_t a, int n) {
  uint64_t unused;
  char *discard = (char *)&unused;
  *p = (char)a;
  int off2 = (n & 3) == 3;
  uint64_t v2 = off2 ? a >> 8 : a;
  FFF_COPY(fff_slot(p + off2, discard, n, 2), &v2, 2);
  uint64_t v4 = a >> ((n & 3) * 8);
  FFF_COPY(fff_slot(p + (n & 3), discard, n, 4), &v4, 4);
}
// The eight-byte store ends at the last digit for lengths 8..15.
// For 16..18 it overlaps the full block already written by the caller.
FFF_FORCE FFF_INLINE void fff_part(char *p, uint64_t a, uint64_t b, int n) {
  uint64_t unused;
  char *discard = (char *)&unused;
  unsigned k = (n & 7) * 8;
  uint64_t last = (a >> k) | ((b << 1) << (63 - k));
  FFF_COPY(fff_slot(p + (n & 7), discard, n, 8), &last, 8);
  fff_tiny(p, a, n);
}
#endif
