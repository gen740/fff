// The input to the converter is the first 19
// significant decimal digits, scaled to the position of the last retained
// digit.
FFF_DATA uint64_t fff_factors[] = {
#include "powers.inc"
};
FFF_TEMPLATE FFF_CX bool fff_digit(FFF_CHAR c) {
  return c >= (FFF_CHAR)('0') && c <= (FFF_CHAR)('9');
}

// Exact comparison with the SINGLE rounding boundary in the error interval.
// The midpoint is (2*significand+1)*2^k. Write it as decimal blocks,
// multiplying by 5^-k and moving the decimal point when k is negative.
// Binary64 needs at most 54 bits times 5^1075, i.e. fewer than 770 digits.
FFF_TEMPLATE
FFF_COLD_FN bool fff_above(const FFF_CHAR *p, const FFF_CHAR *last,
                           FFF_CHAR dot, uint64_t m, int q,
                           uint64_t significand, int k, bool odd) {
  const uint32_t radix = 1000000000;
  uint32_t blocks[88] = {0};
  unsigned used = 0;
  for (uint64_t x = 2 * significand + 1; x; x /= radix)
    blocks[used++] = x % radix;
  int adjust = k < 0 ? k : 0;
  while (k) {
    uint64_t mul = 1;
    if (k <= -12) {
      mul = 244140625;
      k += 12;
    } else if (k >= 29) {
      mul = 1u << 29;
      k -= 29;
    } else if (k < 0) {
      mul = 5;
      ++k;
    } else {
      mul = 2;
      --k;
    }
    uint64_t carry = 0;
    for (unsigned i = 0; i < used; ++i) {
      uint64_t v = blocks[i] * mul + carry;
      blocks[i] = v % radix;
      carry = v / radix;
    }
    if (carry)
      blocks[used++] = (uint32_t)(carry);
  }
  int order = adjust + (int)(used - 1) * 9 + 1;
  uint32_t place = 1;
  while (blocks[used - 1] / place >= 10) {
    place *= 10;
    ++order;
  }
  // integer_times_pow10 has no input string. Only an ambiguous midpoint
  // needs its exact decimal digits, so materialize them here on demand.
  FFF_CHAR digits[20];
  if (!p) {
    unsigned offset = 20;
    for (uint64_t v = m; v; v /= 10)
      digits[--offset] = (FFF_CHAR)('0' + v % 10);
    p = digits + offset;
    last = digits + 20;
  }
  int input = q;
  for (; m; m /= 10)
    ++input;
  if (input != order)
    return input > order;
  while (p != last && (*p == (FFF_CHAR)('0') || *p == dot))
    ++p;
  while (used) {
    uint32_t v = blocks[--used];
    while (place) {
      if (p != last && *p == dot)
        ++p;
      unsigned x = p == last ? 0 : (unsigned)(*p++ - (FFF_CHAR)('0')),
               y = v / place;
      if (x != y)
        return x > y;
      v %= place;
      place /= 10;
    }
    place = radix / 10;
  }
  while (p != last) {
    FFF_CHAR c = *p++;
    if (c != dot && c != (FFF_CHAR)('0'))
      return true;
  }
  return odd;
}

FFF_CX uint64_t fff_high_product(uint64_t a, uint64_t b) {
#if defined(__SIZEOF_INT128__) && !defined(FFF_LIMBS) && !defined(FFF_PURE_C)
  return (uint64_t)(((__uint128_t)(a)*b) >> 64);
#else
  uint64_t x = a >> 32, y = b >> 32;
  uint64_t t =
      x * (uint32_t)(b) + ((uint64_t)((uint32_t)(a)) * (uint32_t)(b) >> 32);
  return x * y + (t >> 32) + ((y * (uint32_t)(a) + (uint32_t)(t)) >> 32);
#endif
}
FFF_TEMPLATE
FFF_FORCE FFF_CX FFF_RESULT fff_binary(const FFF_CHAR *start,
                                       const FFF_CHAR *digits_end,
                                       const FFF_CHAR *next, FFF_CHAR dot,
                                       uint64_t m, int64_t q, bool tail,
                                       bool neg, bool single) {
  const int f = single ? 23 : 52;
  const int bias = single ? 127 : 1023;
  const uint64_t inf = (uint64_t)(2 * bias + 1) << f;
  uint64_t bits = 0;
  if (m && q >= -342) {
    if (q > 308)
      bits = inf;
    else {
      int z;
      uint64_t h;
#if defined(FFF_PRODUCT) && defined(__GNUC__)
      if (!FFF_CONSTANT()) {
        uint64_t shift, norm;
#if defined(__aarch64__)
        __asm__("clz %0,%3\n"
                "lsl %1,%3,%0\n"
                "umulh %2,%1,%4"
                : "=&r"(shift), "=&r"(norm), "=r"(h)
                : "r"(m), "r"(fff_factors[q + 342]));
#elif defined(__BMI2__) && defined(__LZCNT__)
        uint64_t low;
        __asm__("lzcntq %4,%0\n"
                "shlxq %0,%4,%1\n"
                "mulxq %5,%2,%3"
                : "=&r"(shift), "=&d"(norm), "=&r"(low), "=r"(h)
                : "r"(m), "rm"(fff_factors[q + 342])
                : "cc");
#else
#error FFF_PRODUCT requires AArch64 or x86 BMI2 and LZCNT
#endif
        z = (int)(shift);
      } else
#endif
      {
        z = fff_clz(m);
        h = fff_high_product(m << z, fff_factors[q + 342]);
      }
      int top = 62 + (int)(h >> 63);
      // Bias before shifting so negative decimal exponents also use a
      // nonnegative dividend on all C implementations.
      int e = (int)(((q * 1741647 + 1200LL * 524288) >> 19) - 1200) + top + 1 -
              z; // floor(log2(value))
      if ((unsigned)(e + bias - 1) < (unsigned)(2 * bias)) {
        unsigned shift = top - f;
        uint64_t half = (uint64_t)(1) << (shift - 1);
        uint64_t rem = h & (half * 2 - 1);
        uint64_t sig = h >> shift;
        bool up = rem > half;
        if (half - rem <= (tail ? 17u : 1u)) {
          uint64_t norm = m << z, lo = norm * fff_factors[q + 342];
          if (rem == half && lo)
            up = true;
          else if (!tail && rem < half && lo <= ~norm)
            up = false;
          else
            up = fff_above(start, digits_end, dot, m, (int)(q), sig, e - f - 1,
                           sig & 1);
        }
        bits =
            ((uint64_t)(e + bias - 1) << f) + (uint64_t)(sig) + (uint64_t)(up);
      } else if (e > bias)
        bits = inf;
      else {
        int normal = e < 1 - bias ? 1 - bias : e;
        int shift = top - f + normal - e;
        if (shift <= 64) {
          uint64_t half = (uint64_t)(1) << (shift - 1);
          uint64_t rem = h & (half * 2 - 1);
          uint64_t sig = shift == 64 ? 0 : h >> shift;
          bool up = rem > half;
          // Dropping the low product and the fractional table limb costs
          // <2 units of h. A discarded decimal tail adds <2^z (z<=4).
          // The exact value is always at or above this lower bound.
          if (half - rem <= (tail ? 17u : 1u))
            up = fff_above(start, digits_end, dot, m, (int)(q), sig,
                           normal - f - 1, sig & 1);
          bits = ((uint64_t)(normal + bias - 1) << f) + (uint64_t)(sig) +
                 (uint64_t)(up);
        }
      }
    }
  }
  FFF_RESULT result = {next, m && (bits == 0 || bits == inf) ? ERANGE : 0,
                       bits | ((uint64_t)neg << (single ? 31 : 63))};
  return result;
}
