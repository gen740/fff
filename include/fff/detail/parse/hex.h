// Hex digits already describe a binary significand. Keep enough bits for
// either precision and round once, including across the normal boundary.
FFF_CX uint64_t fff_hex_bits(uint64_t m, int64_t scale, bool sticky,
                             bool single) {
  const int f = single ? 23 : 52, bias = single ? 127 : 1023;
  const uint64_t infinity = (uint64_t)(2 * bias + 1) << f;
  int z = fff_clz(m);
  int64_t e = scale + 63 - z;
  if (e > bias)
    return infinity;
  if (e < -bias - f)
    return 0;
  uint64_t normalized = m << z;
  int normal = e < 1 - bias ? 1 - bias : (int)e;
  unsigned drop = (unsigned)(63 - f + normal - e);
  uint64_t unit = (uint64_t)1 << (drop - 1);
  uint64_t retained = drop == 64 ? 0 : normalized >> drop;
  bool round = (normalized & unit) &&
               (sticky || (retained & 1) || (normalized & (unit - 1)));
  return ((uint64_t)(normal + bias - 1) << f) + retained + round;
}

FFF_TEMPLATE
FFF_COLD_FN FFF_RESULT fff_hex(const FFF_CHAR *first, const FFF_CHAR *end,
                               bool single, unsigned f, FFF_CHAR dot) {
  bool neg = *first == '-';
  const FFF_CHAR *start =
      first + (neg || (*first == '+' && fff_has(f, FFF_ALLOW_LEADING_PLUS)));
  const FFF_CHAR *p = start;
  bool point = false, any = false, sticky = false;
  uint64_t m = 0;
  int64_t scale = 0;
  while (p != end) {
    uint32_t c = (uint32_t)*p, lower = c | 32u;
    unsigned digit;
    if (c - '0' < 10)
      digit = c - '0';
    else if (lower - 'a' < 6)
      digit = lower - 'a' + 10;
    else if (!point && *p == dot) {
      point = true;
      ++p;
      continue;
    } else
      break;
    any = true;
    if (m >> 60) {
      sticky |= digit != 0;
      if (!point)
        scale += 4;
    } else {
      m = (m << 4) | digit;
      if (point)
        scale -= 4;
    }
    ++p;
  }
  if (!any)
    return fff_special(first, start, end, single, neg, f);
  const FFF_CHAR *digits_end = p;
  bool sci = fff_has(f, FFF_SCIENTIFIC), fixed = fff_has(f, FFF_FIXED);
  if ((sci || !fixed) && p != end && (*p == 'p' || *p == 'P'))
    scale += fff_exponent(&p, end);
  if (sci && !fixed && p == digits_end)
    FFF_RETURN(first, FFF_EINVAL, 0);
  uint64_t bits = m ? fff_hex_bits(m, scale, sticky, single) : 0;
  uint64_t inf = single ? 0x7f800000u : 0x7ff0000000000000ULL;
  int error = m && (!bits || bits == inf) ? FFF_ERANGE : 0;
  FFF_RETURN(p, error, bits | ((uint64_t)neg << (single ? 31 : 63)));
}
