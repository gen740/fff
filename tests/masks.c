// Verify digit compaction and the first two stops independently of rounding.
#include <assert.h>
#include <fff/fff_c.h>
#include <stdio.h>

static void check(const char *p, int len) {
  int sign = p[0] == '-', dot = sign;
  uint64_t m = 0;
  while (dot < len && p[dot] >= '0' && p[dot] <= '9')
    m = m * 10 + (unsigned)(p[dot++] - '0');
  int n = dot;
  if (dot == sign) {
    dot = n = 0;
  } else if (n < len && p[n] == '.') {
    ++n;
    while (n < len && p[n] >= '0' && p[n] <= '9')
      m = m * 10 + (unsigned)(p[n++] - '0');
  }
#if defined(FFF_STOPS) || defined(FFF_MASK) || defined(FFF_NIBBLE)
  // Archived candidates in bench/check-arm.sh use the original signature.
  fff_prefix h = fff_head(p, p + len, false, len == 16, false);
#else
  bool exponent = false;
  fff_prefix h = fff_head(p, p + len, len == 16, &exponent);
#ifdef CHECK_EXPONENT_MASK
  if (n && n < 16)
    assert(exponent == (n < len && (p[n] == 'e' || p[n] == 'E')));
#endif
#endif
  assert(m == h.m && dot == h.point && n == h.n);
}

int main(void) {
  char p[16];
  // Enumerate every pattern of non-digits, including stops after the end
  // of the token. Later points must never hide an earlier terminator.
  for (unsigned bits = 0; bits < 65536; bits++) {
    for (unsigned dots = 0; dots < 4; dots++) {
      for (int i = 0; i < 16; i++) {
        unsigned bit = 1u << i;
        p[i] = (bits & bit) ? ((dots & (1u << (i & 1))) ? '.' : ',')
                            : (char)('1' + i % 9);
      }
      check(p, 16);
      p[0] = '-';
      check(p, 16);
    }
  }
#ifdef CHECK_EXPONENT_MASK
  const int minimum = 1;
#else
  const int minimum = 4;
#endif
  for (int n = minimum; n <= 16; n++)
    for (int neg = 0; neg < 2; neg++)
      for (int a = neg; a < n; a++)
        for (int b = neg; b < n; b++)
          for (unsigned c = 0; c < 256; c++) {
            memset(p, '7', 16);
            if (neg)
              p[0] = '-';
            p[a] = '.';
            p[b] = (char)c;
            check(p, n);
          }
  puts("prefix masks passed");
}
