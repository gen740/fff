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
FFF_FORCE FFF_INLINE char *fff_u32_digits(char *p, uint32_t x, bool neg,
                                          bool overwrite);
FFF_FORCE FFF_INLINE char *fff_u64_digits(char *p, uint64_t x, bool neg,
                                          bool overwrite);
#endif
FFF_FORCE FFF_CX fff_to_result fff_write_integer(char *p, char *end, uint64_t m,
                                                 bool neg, int base, bool small,
                                                 bool overwrite) {
  (void)small;
  (void)overwrite;
  if (base == 10) {
#if FFF_LITTLE
    if (!FFF_CONSTANT() && end - p >= (small ? 10 : 20) + (int)neg)
      return fff_written(small ? fff_u32_digits(p, (uint32_t)m, neg, overwrite)
                               : fff_u64_digits(p, m, neg, overwrite),
                         0);
#endif
    unsigned n = fff_width(m);
    if ((size_t)(end - p) < n + neg)
      return fff_written(end, EOVERFLOW);
    // At least one digit fits. A positive number overwrites the sign.
    *p = '-';
    p += neg;
    if (FFF_CONSTANT()) {
      fff_decimal_chars(p + n, m, n);
      return fff_written(p + n, 0);
    }
    // Reduce the low and high blocks independently. The two ends of
    // each copy may overlap, but all writes stay inside the digit span.
    char buf[20];
    fff_write_eight(buf + 12, (unsigned)(m % 100000000));
    if (n > 8) {
      uint64_t hi = m / 100000000;
      fff_write_eight(buf + 4, (unsigned)(hi % 100000000));
      fff_write_four(buf, (unsigned)(hi / 100000000));
    }
    const char *src = buf + 20 - n;
    if (n >= 8) {
      memcpy(p, src, 8);
      if (n > 16)
        memcpy(p + 8, src + 8, 4);
      memcpy(p + n - 8, buf + 12, 8);
    } else if (n >= 4) {
      memcpy(p, src, 4);
      memcpy(p + n - 4, buf + 16, 4);
    } else {
      p[0] = src[0];
      p[n / 2] = src[n / 2];
      p[n - 1] = buf[19];
    }
    return fff_written(p + n, 0);
  }
  if (base < 2 || base > 36)
    return fff_written(p, EINVAL);
  char tmp[64];
  unsigned n = 0;
  do {
    unsigned v = (unsigned)(m % (unsigned)base);
    tmp[n++] = (char)(v < 10 ? '0' + v : 'a' + v - 10);
    m /= (unsigned)base;
  } while (m);
  if ((size_t)(end - p) < n + neg)
    return fff_written(end, EOVERFLOW);
  if (neg)
    *p++ = '-';
  while (n)
    *p++ = tmp[--n];
  return fff_written(p, 0);
}

typedef struct {
  uint64_t hi, lo;
} fff_multiplier;
FFF_DATA fff_multiplier fff_write_factors[] = {
#include "format_powers.inc"
};

// For a nonzero m, calculate floor(m * 2^(e-2) / 10^q). Subtracting
// one from the table entry gives the strict floor (ceil minus one).
// tools/format_powers.py verifies both bounds over all m < 2^56.
FFF_CX uint64_t fff_scaled(fff_multiplier t, unsigned shift, uint64_t m,
                           bool strict) {
  t.hi -= strict && t.lo == 0;
  t.lo -= strict;
  uint64_t a = fff_high_product(t.lo, m);
  uint64_t b = t.hi * m + a;
  uint64_t c = fff_high_product(t.hi, m) + (b < a);
  return shift >= 128 ? c >> (shift - 128)
                      : (c << (128 - shift)) | (b >> (shift - 64));
}

typedef struct {
  uint64_t digits;
  int q;
} fff_decimal_rep;
FFF_CX fff_decimal_rep fff_shortest(uint64_t m, int e, bool narrow) {
  // Choose a decimal step no wider than the binary rounding interval.
  // At a normal power of two, the predecessor can be half as far away.
  int q = (((e - (int)narrow) * 78913 + 400 * 262144) >> 18) - 400;
  int b = (((-q) * 1741647 + 1200 * 524288) >> 19) - 1200;
  unsigned shift = (unsigned)(129 - b - e);
  fff_multiplier t = fff_write_factors[324 + q];
  bool even = (m & 1) == 0;
  uint64_t lo = fff_scaled(t, shift, 4 * m - 2 + narrow, even) + 1;
  uint64_t hi = fff_scaled(t, shift, 4 * m + 2, !even);
  uint64_t twice = fff_scaled(t, shift, 8 * m, false);
  uint64_t v = twice / 2;
  bool up = (twice & 1) != 0;
  bool exact = twice != fff_scaled(t, shift, 8 * m, true);
  bool tie = up && exact;
  bool integer = !up && exact;
  while ((lo + 9) / 10 <= hi / 10) {
    lo = (lo + 9) / 10;
    hi /= 10;
    unsigned last = (unsigned)(v % 10);
    tie = last == 5 && integer;
    integer = last == 0 && integer;
    up = last >= 5;
    v /= 10;
    ++q;
  }
  v += up && (!tie || (v & 1));
  fff_decimal_rep r = {v < lo ? lo : v > hi ? hi : v, q};
  return r;
}

// On Apple Silicon save general registers in the cold callees of
// an inlined loop. Restrict the calling convention to internal helpers.
#if defined(__clang__) && defined(__aarch64__) && defined(__APPLE__) &&        \
    defined(FFF_HAS_VECTOR)
#define FFF_WRITER_SAVE __attribute__((preserve_most))
#else
#define FFF_WRITER_SAVE
#endif
#if defined(__GNUC__) && !defined(FFF_NO_BUILTINS)
#define FFF_WRITE_RARE(c) __builtin_expect((c), 0)
#else
#define FFF_WRITE_RARE(c) (c)
#endif

FFF_WRITER_SAVE FFF_COLD_FN fff_to_result fff_write_float_exact(char *p,
                                                                char *end,
                                                                uint64_t raw,
                                                                bool single) {
  int f = single ? 23 : 52;
  int bias = single ? 127 : 1023;
  bool neg = (raw >> (single ? 31 : 63)) != 0;
  unsigned exponent = (unsigned)(raw >> f) & (unsigned)(2 * bias + 1);
  uint64_t fraction = raw & (((uint64_t)1 << f) - 1);
  if (exponent == (unsigned)(2 * bias + 1)) {
    if (end - p < 3 + (int)neg)
      return fff_written(end, EOVERFLOW);
    if (neg)
      *p++ = '-';
    const char *s = fraction ? "nan" : "inf";
    for (int i = 0; i < 3; ++i)
      *p++ = s[i];
    return fff_written(p, 0);
  }
  if (exponent == 0 && fraction == 0)
    return fff_write_integer(p, end, 0, neg, 10, true, false);
  int e = (exponent ? (int)exponent : 1) - bias - f;
  uint64_t m = fraction + (exponent ? ((uint64_t)1 << f) : 0);
  fff_decimal_rep r = fff_shortest(m, e, !fraction && exponent > 1);
  int n = (int)fff_width(r.digits);
  int point = n + r.q;
  int power = point - 1;
  unsigned abs_power = (unsigned)(power < 0 ? -power : power);
  int sci = n + (n > 1) + 4 + (abs_power >= 100);
  int fixed = r.q >= 0 ? point : point > 0 ? n + 1 : 2 - r.q;
  bool scientific = sci < fixed;
  int length = scientific ? sci : fixed;
  if (end - p < length + (int)neg)
    return fff_written(end, EOVERFLOW);
  if (neg)
    *p++ = '-';
  if (scientific) {
    fff_decimal_chars(p + n + (n > 1), r.digits, (unsigned)n);
    if (n > 1) {
      p[0] = p[1];
      p[1] = '.';
    }
    p += n + (n > 1);
    *p++ = 'e';
    *p++ = power < 0 ? '-' : '+';
    if (abs_power >= 100)
      *p++ = (char)('0' + abs_power / 100);
    fff_write_two(p, abs_power % 100);
    p += 2;
  } else if (r.q >= 0) {
    // In fixed notation all digits up to the units place cost the
    // same space. Write the exact integer, even beyond UINT64_MAX.
    if (r.q > 0 && e > 0) {
      uint64_t low = (m % 100000000) << e;
      uint64_t high = ((m / 100000000) << e) + low / 100000000;
      if (high) {
        fff_decimal_chars(p + point - 8, high, (unsigned)(point - 8));
        fff_write_eight(p + point - 8, (unsigned)(low % 100000000));
      } else
        fff_decimal_chars(p + point, low, (unsigned)point);
    } else {
      fff_decimal_chars(p + n, r.digits, (unsigned)n);
      for (int i = n; i < point; ++i)
        p[i] = '0';
    }
    p += point;
  } else if (point <= 0) {
    *p++ = '0';
    *p++ = '.';
    for (int i = point; i < 0; ++i)
      *p++ = '0';
    p += n;
    fff_decimal_chars(p, r.digits, (unsigned)n);
  } else {
    fff_decimal_chars(p + n + 1, r.digits, (unsigned)n);
    for (int i = 0; i < point; ++i)
      p[i] = p[i + 1];
    p[point] = '.';
    p += n + 1;
  }
  return fff_written(p, 0);
}

#if FFF_LITTLE
#include "format_grid.inc"

// For a regular binary interval use P = 2^e / 10^(q+1) and B = 2^32
// or 2^64. Split m * ceil(P * B^2) into z + r/B, dropping the low limb.
// A coarse integer fits when r <= h or r >= B-h-1. Adding h+1 merges
// these into one unsigned comparison, and carry selects z+1. The generator
// certifies both endpoints for every significand, including even/odd ties.
// Otherwise the next finer grid is sufficient. Round 10*r/B to the nearest
// digit. The error in 10*m*P is below 10/B, so defer possible midpoints
// within 16/B to the exact interval writer.
FFF_FORCE FFF_INLINE uint64_t fff_grid_digits(uint64_t m, int e, bool single,
                                              unsigned expo, unsigned *tail,
                                              int *power) {
  // Integer approximations to floor(e * log10(2)), checked per exponent.
  int q = single ? (((e * 1233 + 46 * 4096) >> 12) - 46)
                 : (((e * 78913 + 324 * 262144) >> 18) - 324);
  bool near_half;
  uint64_t out;
  unsigned d;
  uint64_t z;
  if (single) {
    uint64_t t = fff_grid32[expo - 1];
    z = fff_high_product(m, t);
    unsigned r = (unsigned)((m * t) >> 32);
    unsigned h = (unsigned)(t >> 33) - (unsigned)(m & 1);
    unsigned shifted = r + h + 1;
    unsigned close = shifted <= 2 * h + 1;
    unsigned u = (unsigned)((uint64_t)r * 20 >> 32);
    z += shifted < r;
    d = close ? 0 : (u + 1) / 2;
    out = 10 * (unsigned)z + d;
    near_half = ((unsigned)(r * 10 - 0x80000000u + 16) <= 32);
  } else {
    fff_multiplier t = fff_grid64[expo - 1];
    uint64_t a = fff_high_product(t.lo, m);
    uint64_t r = t.hi * m + a;
    z = fff_high_product(t.hi, m) + (r < a);
    uint64_t h = (uint64_t)(t.hi >> 1) - (m & 1);
    uint64_t shifted = r + h + 1;
    unsigned close = shifted <= 2 * h + 1;
    unsigned u = (unsigned)fff_high_product(r, 20);
    z += shifted < r;
    d = close ? 0 : (u + 1) / 2;
    out = 10 * z + d;
    near_half = ((r * 10 - 0x8000000000000000ULL + 16) <= 32);
  }
  // The fine integer has 7..9 or 16..17 digits. Keep exactly 8 or
  // 16 for the vector writer and save an optional last digit separately.
  int extra = z >= (single ? 10000000 : 1000000000000000ULL);
  int small = single && z < 1000000;

  *tail = extra ? d : 0;
  *power = q + (single ? 7 : 15) - small + extra;
  if (single)
    out = small ? 10 * (unsigned)out : (unsigned)out;
  return near_half ? 0 : extra ? z : out;
}

FFF_INLINE int fff_used_bytes(uint64_t x) { return (71 - fff_clz(x)) / 8; }
// Each division produces quotient and remainder in adjacent lanes.
// For example, (x << 16) - (10000 * 65536 - 1) * (x / 10000)
// packs x / 10000 in the low half and x % 10000 in the high half.
FFF_INLINE uint32_t fff_split_four(uint32_t x) {
  return (x << 16) - 655359999u * (x / 10000);
}

#include "format_kernel.h"

// The digits are binary bytes. Count trailing zeros before adding ASCII.
#include "format_quads.inc"
#include "format_scales.inc"
FFF_FORCE FFF_INLINE uint64_t fff_eightq(uint32_t x) {
  return fff_quad[x / 10000] | ((uint64_t)fff_quad[x % 10000] << 32);
}
// Split at 10^8, 10^4, 100 and 10. Count trailing zero digits before
// adding ASCII '0', so trimming never needs a divide or a byte loop.
FFF_FORCE FFF_INLINE int fff_digit_block(uint64_t *words, uint64_t v,
                                         bool single) {
  uint32_t high = single ? 0 : (uint32_t)(v / 100000000);
  uint32_t low = single ? (uint32_t)v : (uint32_t)v - high * 100000000;
  uint64_t a = 0, b = 0;
#if !defined(FFF_ASM) && !defined(FFF_INTRINSICS) && !defined(FFF_WRITE_TRIAL)
  b = fff_eightq(low);
  if (!single)
    a = fff_eightq(high);
#elif defined(FFF_HAS_VECTOR) && defined(__aarch64__)
  uint32x2_t bits;
  if (single) {
    bits = vdup_n_u32(fff_split_four(low));
  } else {
    uint32x2_t halves = vcreate_u32(((uint64_t)low << 32) | high);
    uint32x2_t top = vshrn_n_u64(vmull_n_u32(halves, 3518437209u), 32);
    top = vshr_n_u32(top, 13);
    bits = vmls_n_u32(vshl_n_u32(halves, 16), top, 655359999);
  }
  uint8x16_t d = fff_pack_digits(vreinterpret_u16_u32(bits));
  a = vgetq_lane_u64(vreinterpretq_u64_u8(d), 0);
  b = vgetq_lane_u64(vreinterpretq_u64_u8(d), 1);
#elif defined(FFF_HAS_VECTOR) && defined(__x86_64__) && defined(__SSSE3__)
  uint32_t u = fff_split_four(low);
  uint32_t w = fff_split_four(high);
  __m128i d = fff_pack_digits(u, w, single, &b);
  a = _mm_cvtsi128_si64(d);
#else
  char buf[16];
  if (!single) {
    fff_write_eight(buf, high);
    memcpy(&a, buf, 8);
    a ^= 0x3030303030303030ULL;
  }
  fff_write_eight(buf + 8, low);
  memcpy(&b, buf + 8, 8);
  b ^= 0x3030303030303030ULL;
#endif
  words[0] = (single ? b : a) | 0x3030303030303030ULL;
  words[1] = b | 0x3030303030303030ULL;
  if (single)
    return fff_used_bytes(b);
#if !defined(FFF_ASM) && !defined(FFF_INTRINSICS) && !defined(FFF_WRITE_TRIAL)
  return fff_used_bytes(b ? b : a) + 8 * (b != 0);
#elif defined(FFF_HAS_VECTOR) && defined(__x86_64__) && defined(__SSSE3__)
  return 64 - fff_clz((unsigned)_mm_movemask_epi8(
                  _mm_cmpgt_epi8(d, _mm_setzero_si128())));
#elif defined(FFF_HAS_VECTOR) && defined(__aarch64__)
  // One set nibble per nonzero digit.
  uint16x8_t mask = vreinterpretq_u16_u8(vtstq_u8(d, d));
  uint64_t packed = vget_lane_u64(vreinterpret_u64_u8(vshrn_n_u16(mask, 4)), 0);
  return 16 - fff_clz(packed) / 4;
#else
  return fff_used_bytes(b ? b : a) + 8 * (b != 0);
#endif
}
// Redirect a store that would cross the result boundary to a local word.
// LLVM can expand independent pointer selects into unpredictable
// branches on x86. CMOV is part of the x86-64 baseline.
#if defined(__x86_64__) && defined(__GNUC__) && !defined(FFF_PURE_C) &&        \
    !defined(FFF_INTRINSICS) && !defined(FFF_DISABLE_SIMD) &&                  \
    !defined(FFF_SWAR) && !defined(FFF_PORTABLE)
#define FFF_WRITE_CMOV
#endif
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
  memcpy(fff_slot(p + off2, discard, n, 2), &v2, 2);
  uint64_t v4 = a >> ((n & 3) * 8);
  memcpy(fff_slot(p + (n & 3), discard, n, 4), &v4, 4);
}
// The eight-byte store ends at the last digit for lengths 8..15.
// For 16..18 it overlaps the full block already written by the caller.
FFF_FORCE FFF_INLINE void fff_part(char *p, uint64_t a, uint64_t b, int n) {
  uint64_t unused;
  char *discard = (char *)&unused;
  unsigned k = (n & 7) * 8;
  uint64_t last = (a >> k) | ((b << 1) << (63 - k));
  memcpy(fff_slot(p + (n & 7), discard, n, 8), &last, 8);
  fff_tiny(p, a, n);
}
// Split by 10^8, write the leading fragment, then overwrite any
// overlap with the complete low blocks. Overwrite mode has room for
// 10 or 20 magnitude bytes even when the result is just one digit.
FFF_FORCE FFF_INLINE char *fff_u32_digits(char *p, uint32_t x, bool neg,
                                          bool overwrite) {
  unsigned n = fff_width(x);
  unsigned hi = x / 100000000;
  uint64_t w[2];
  fff_digit_block(w, x - hi * 100000000, true);
  *p = '-';
  p += neg;
  uint16_t two;
  memcpy(&two, fff_pairs + hi * 2 + (n == 9), 2);
  if (overwrite) {
    unsigned prefix = n > 8 ? n - 8 : 0;
    uint64_t low = w[0] >> ((8 + prefix - n) * 8);
    memcpy(p, &two, 2);
    memcpy(p + prefix, &low, 8);
    return p + n;
  }
  uint64_t first = n <= 8 ? w[0] >> ((8 - n) * 8) : two;
  uint64_t unused;
  char *discard = (char *)&unused;
  fff_tiny(p, first, n);
  memcpy(fff_slot(p + (n & 7), discard, n, 8), w, 8);
  return p + n;
}
FFF_FORCE FFF_INLINE char *fff_u64_digits(char *p, uint64_t m, bool neg,
                                          bool overwrite) {
  uint64_t upper = m / 100000000;
  unsigned v = (unsigned)(m - upper * 100000000);
  unsigned h = (unsigned)(upper / 100000000);
  unsigned u = (unsigned)upper - h * 100000000;
  unsigned n = fff_width(m);
  uint64_t a = fff_eightq(v) | 0x3030303030303030ULL;
  uint64_t b = fff_eightq(u) | 0x3030303030303030ULL;
  uint64_t c = (uint64_t)(fff_quad[h] | 0x30303030u) << 32;
  uint64_t first = (n > 16 ? c : n > 8 ? b : a) >> (((0u - n) & 7) * 8);
  uint64_t middle = n >= 16 ? b : a;
  *p = '-';
  p += neg;
  if (overwrite) {
    // For one or two blocks, the last store covers the unused middle.
    unsigned lead = ((n - 1) & 7) + 1;
    memcpy(p, &first, 8);
    memcpy(p + lead, &b, 8);
    memcpy(p + (n > 16 ? n - 8 : lead), &a, 8);
    return p + n;
  }
  fff_tiny(p, first, n);
  uint64_t discard;
  memcpy(fff_slot(p + (n & 7), (char *)&discard, n, 8), &middle, 8);
  memcpy(fff_slot(p + (n & 7) + 8, (char *)&discard, n, 16), &a, 8);
  return p + n;
}
// Duplicate a byte at the decimal point. The last digit is stored
// separately, and the point overwrites the duplicate.
#if defined(FFF_HAS_VECTOR) &&                                                 \
    (defined(__aarch64__) || (defined(__x86_64__) && defined(__SSSE3__)))
FFF_DATA unsigned char fff_dot_masks[17][16] = {
    {255, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14},
    {0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14},
    {0, 1, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14},
    {0, 1, 2, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14},
    {0, 1, 2, 3, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14},
    {0, 1, 2, 3, 4, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14},
    {0, 1, 2, 3, 4, 5, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14},
    {0, 1, 2, 3, 4, 5, 6, 6, 7, 8, 9, 10, 11, 12, 13, 14},
    {0, 1, 2, 3, 4, 5, 6, 7, 7, 8, 9, 10, 11, 12, 13, 14},
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 8, 9, 10, 11, 12, 13, 14},
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 9, 10, 11, 12, 13, 14},
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 10, 11, 12, 13, 14},
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 11, 12, 13, 14},
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 12, 13, 14},
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 13, 14},
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 14},
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
};
#endif

// For 1 <= e <= 19, the fixed integer has 16..22 digits and can
// exceed 64 bits. Split before shifting. The high part fits in 16
// digits. The overlapping copies write only the high part's span.
FFF_WRITER_SAVE FFF_INLINE char *fff_exact_large(char *p, uint64_t m, int e,
                                                 int point) {
  uint64_t low = (m % 100000000) << e;
  uint64_t high = ((m / 100000000) << e) + low / 100000000;
  uint64_t block[2];
  fff_digit_block(block, high, false);
  const char *buf = (const char *)block;
  memcpy(p, buf + (24 - point), 8);
  memcpy(p + point - 16, buf + 8, 8);
  fff_write_eight(p + point - 8, (unsigned)(low % 100000000));
  return p + point;
}
FFF_FORCE FFF_INLINE char *fff_write_normal(char *first, uint64_t raw,
                                            bool single, bool overwrite) {
  int f = single ? 23 : 52, bias = single ? 127 : 1023;
  bool neg = (raw >> (single ? 31 : 63)) != 0;
  unsigned ex = (unsigned)(raw >> f) & (unsigned)(2 * bias + 1);
  uint64_t frac = raw & (((uint64_t)1 << f) - 1);
  int e = (int)ex - bias - f;
  uint64_t m = frac + ((uint64_t)1 << f);
  // T = 2^(64+e) * 10^k is an exact integer. A decimal grid point
  // lies in the rounding interval iff adding half a step to the
  // residue gives a value below T (mod 2^64). Carry rounds up.
  // The generator checks T < 2^64, excludes endpoint ties and
  // verifies the fixed notation range, including powers of two.
  if (!FFF_WRITE_RARE(ex - (unsigned)(bias - 7) > 23)) {
    fff_write_scale v = fff_write_scales[ex - (unsigned)(bias - 7)];
    uint64_t t = single ? v.mul : v.mul >> 29;
    uint64_t r = m * t;
    uint64_t rem = r + (t >> 1);
    uint64_t units = fff_high_product(m, t) + (rem < r);
    if (!FFF_WRITE_RARE((rem >= t) | (units >= 10000000))) {
      uint64_t words[2];
      int used = fff_digit_block(words, units, true);
      uint64_t digits = words[0];
      unsigned dot = (unsigned)v.dot;
      // The seven padded digits use one byte for the point. For
      // dot > 1 at most one leading zero is present. Preserve the
      // units digit and drop the point if the fraction is zero.
      unsigned skip = (units < 1000000) & (dot != 1);
      digits = ((digits >> 8) & v.low) | v.sep | (digits & (~v.low << 8));
#ifdef FFF_WRITE_CMOV
      int len = (int)dot;
      __asm__("cmp{l %k2,%k1| %k1,%k2}\ncmovg{l %k1,%k0| %k0,%k1}"
              : "+r"(len)
              : "r"(used), "r"(dot + 1)
              : "cc");
      len -= (int)skip;
#else
      int len = (used <= (int)dot + 1 ? (int)dot : used) - (int)skip;
#endif
      digits >>= skip * 8;
      *first = '-';
      char *p = first + neg;
      if (overwrite) {
        memcpy(p, &digits, 8);
        return p + len;
      }
      uint64_t dummy;
      char *scratch = (char *)&dummy;
      uint64_t last = digits >> ((len & 3) * 8);
      memcpy(fff_slot(p + (len & 3), scratch, len, 4), &last, 4);
      p[0] = (char)digits;
      *fff_slot(p + 1, scratch, len, 2) = (char)(digits >> 8);
      *fff_slot(p + 2, scratch, len, 3) = (char)(digits >> 16);
      uint64_t discard;
      memcpy(fff_slot(p, (char *)&discard, len, 8), &digits, 8);
      return p + len;
    }
  }
  // Subnormals, non-finites and asymmetric powers of two.
  if (FFF_WRITE_RARE(!frac || ex - 1 >= (unsigned)(bias * 2))) {
    if ((raw << (single ? 33 : 1)) == 0) {
      *first = '-';
      first[neg] = '0';
      return first + neg + 1;
    }
    return NULL;
  }
  unsigned tail;
  int power;
  uint64_t v = fff_grid_digits(m, e, single, ex, &tail, &power);
  if (FFF_WRITE_RARE(!v))
    return NULL;
  int width = single ? 8 : 16;
  int point = power + 1;
  uint64_t words[2];
  int n = fff_digit_block(words, v, single);
  n = tail ? width + 1 : n;
  *first = '-';
  char *p = first + neg;

  // Fixed wins a length tie. Scientific notation needs a point for
  // n > 1 and at least four characters for its exponent. A third
  // exponent digit is possible only when scientific already wins.
  int t = n > 1;
  bool sci = (unsigned)(power + 3 + t) > (unsigned)(n + 6 + 2 * t);
  // For e > 0 a fixed result must contain the exact integer.
  // A point at or before zero needs a leading "0." and zero padding.
  int pos = sci ? 1 : point;
  if (FFF_WRITE_RARE((unsigned)(pos - 1) >= (e > 0 ? 1u : (unsigned)width))) {
    if (e < -f) {
      if (overwrite) {
        // Fixed notation puts at most three zeros after the point.
        memcpy(p, "0.000000", 8);
        p += 2 - point;
        memcpy(p, words, width);
        p[width] = (char)('0' + tail);
        return p + n;
      }
      *p++ = '0';
      *p++ = '.';
      if (point < 0)
        *p++ = '0';
      if (point < -1)
        *p++ = '0';
      if (point < -2)
        *p++ = '0';
      if (n == 16)
        memcpy(p, words, 16);
      else if (n > width) {
        memcpy(p, words, width);
        p[width] = (char)('0' + tail);
      } else
        fff_part(p, words[0], words[1], n);
      return p + n;
    }
    if (!single)
      return fff_exact_large(p, m, e, point);
    uint64_t block[2];
    fff_digit_block(block, m << e, false);
    const char *buf = (const char *)block;
    memcpy(p, buf + (16 - point), 8);
    memcpy(p + point - 8, buf + 8, 8);
    return p + point;
  }
  int len = n > pos ? n + 1 : pos;

  uint64_t high = words[1];
  uint64_t lo = words[0];
  uint64_t end = (high >> 56) | ((uint64_t)(48 + tail) << 8);
#if defined(FFF_HAS_VECTOR) && defined(__aarch64__)
  uint8x16_t d = vld1q_u8((const uint8_t *)words);
  uint8x16_t z = fff_insert_dot(d, &fff_dot_masks[pos]);
  lo = vgetq_lane_u64(vreinterpretq_u64_u8(z), 0);
  high = vgetq_lane_u64(vreinterpretq_u64_u8(z), 1);
#elif defined(FFF_HAS_VECTOR) && defined(__x86_64__) && defined(__SSSE3__)
  __m128i z = fff_insert_dot(_mm_loadu_si128((const __m128i *)words),
                             &fff_dot_masks[pos]);
  lo = _mm_cvtsi128_si64(z);
  high = _mm_cvtsi128_si64(_mm_srli_si128(z, 8));
#else
  // Shift the two words together at the point. Selecting masks avoids
  // a data-dependent branch between the first and second word in Wasm.
  unsigned k = (pos & 7) * 8;
  uint64_t mask = ~0ULL << k;
  uint64_t m1 = pos >= 8 ? 0 : mask;
  uint64_t m2 = pos < 8 ? ~0ULL : pos == 16 ? 0 : mask;
  high = (high & ~m2) | (((high << 8) | (lo >> 56)) & m2);
  lo = (lo & ~m1) | ((lo << 8) & m1);
#endif
  uint64_t exp = fff_exponents[324 + power];
  if (overwrite) {
    // len <= width + 2. Even the full exponent store fits in the
    // reserved 1 + width + 2 + 8 bytes. Its high byte holds the length.
    memcpy(p, &lo, 8);
    if (!single)
      memcpy(p + 8, &high, 8);
    memcpy(p + width, &end, 2);
    p[pos] = '.';
    memcpy(p + len, &exp, 8);
    return p + len + (sci ? exp >> 56 : 0);
  }
  // With 16 digits and a point, the displaced last digit and
  // optional seventeenth significant digit need their own stores.
  if (!single) {
    uint64_t scratch[2];
    char *q = fff_slot(p, (char *)scratch, len, 16);
    memcpy(q, &lo, 8);
    memcpy(q + 8, &high, 8);
    char *u = fff_slot(p + 16, (char *)scratch, len, 17);
    u[0] = (char)end;
    *fff_slot(p + 17, (char *)scratch, len, 18) = (char)(end >> 8);
  }
  fff_part(p, lo, single ? end : high, len);
  uint64_t unused;
  char *trash = (char *)&unused;
  *fff_slot(p + pos, trash, len, pos + 1) = '.';
  p += len;
  char *dst = fff_slot(p, trash, sci, 1);
  memcpy(dst, &exp, 4);
  if (!single)
    *fff_slot(p + 4, trash, (int)(exp >> 56), 5) = (char)(exp >> 32);
  p += sci ? exp >> 56 : 0;
  return p;
}
#endif

FFF_FORCE FFF_CX fff_to_result fff_write_float(char *first, char *end,
                                               uint64_t raw, bool single,
                                               bool overwrite) {
  (void)overwrite;
#if FFF_LITTLE
  // The longest possible outputs fit, so no check is needed between
  // computing the last significant digit and committing the stores.
  if (!FFF_CONSTANT() && end - first >= (single ? 19 : 27)) {
    char *p = fff_write_normal(first, raw, single, overwrite);
    if (p)
      return fff_written(p, 0);
  }
#endif
  return fff_write_float_exact(first, end, raw, single);
}

#undef FFF_WRITE_CMOV
#undef FFF_WRITE_RARE
#undef FFF_WRITER_SAVE
