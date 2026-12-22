#include "oracle.h"
#include <cfenv>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fff/fff.h>
#include <limits>
#include <string>
#include <sys/mman.h>
#include <unistd.h>

// Keep multiple integer and FP values live across the inline kernel.
extern "C" [[gnu::noinline]] uint64_t pressure(const char *p, size_t n,
                                               double *dst, const uint64_t *a,
                                               const double *b) {
  auto x = a[0], y = a[1], z = a[2], w = a[3], t = a[4];
  double u = b[0], v = b[1], s = b[2], r = b[3];
  auto result = fff::from_chars(p, p + n, *dst);
  return x + 3 * y + 5 * z + 7 * w + 11 * t +
         uint64_t(u + v * 2 + s * 4 + r * 8) + size_t(result.ptr - p) +
         unsigned(result.ec);
}
extern "C" [[gnu::noinline]] const char *probe(const char *p, const char *end,
                                               double *out) {
  return fff::from_chars(p, end, *out).ptr;
}
int main() {
  size_t page = sysconf(_SC_PAGESIZE);
  auto base = static_cast<char *>(
      mmap(nullptr, page * 3, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
  if (base == MAP_FAILED || mprotect(base + page, page, PROT_READ | PROT_WRITE))
    return 1;
  auto write = [&](auto x) {
    char ref[40];
    auto expected = std::to_chars(ref, ref + sizeof ref, x);
    auto n = expected.ptr - ref;
    for (int cap = 0; cap <= 40; ++cap) {
      for (char *p : {base + page, base + 2 * page - cap}) {
        for (bool overwrite : {false, true}) {
          if (cap)
            memset(p, '!', cap);
          auto r = overwrite ? fff::to_chars_overwrite(p, p + cap, x)
                             : fff::to_chars(p, p + cap, x);
          if (cap < n ? r.ec != std::errc::value_too_large || r.ptr != p + cap
                      : !r || r.ptr != p + n || memcmp(p, ref, n))
            std::abort();
          if (overwrite && cap >= n)
            continue;
          for (auto i = cap < n ? 0 : n; i < cap; ++i)
            if (p[i] != '!')
              std::abort();
        }
      }
    }
  };
  for (uint64_t x = 1;; x *= 10) {
    write(x - 1);
    write(x);
    write(uint32_t(x));
    write(-int32_t(x % 1000000000));
    if (x > UINT64_MAX / 10)
      break;
  }
  write(INT64_MIN);
  write(UINT64_MAX);
  write(1.25);
  write(1.25f);
  write(3904696585486031.5);
  write(-911241.774168025);
  write(-999999936.0f);
  write(1e-99);
  write(-1e-100);
  write(std::numeric_limits<float>::denorm_min());
  write(-std::numeric_limits<double>::denorm_min());
  write(-1.2345678e-35f);
  write(-0.00012345678f);
  write(-0.00012345678901234567);
  write(-1.2345678901234567e+280);
  write(-0.0f);
  write(-0.0);
  for (double x : {-1.2345678901234567e-250, -0.0001, -0.123, 1.0, 12345.25,
                   123456792.0, 1.2345678901234568e20, -1.7976931348623157e308})
    write(x);
  for (float x : {-1.2345679e-30f, -0.0009f, -0.5f, 987.125f, 123456792.0f,
                  -3.4028235e38f})
    write(x);
  const uint64_t a[] = {17, 31, 47, 67, 89};
  const double b[] = {19, 37, 53, 71};
  size_t count = 0;
  for (int mode : {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO}) {
    if (std::fesetround(mode))
      return 1;
    auto check = [&](std::string str) {
      for (auto p : {base + page, base + 2 * page - str.size()}) {
        size_t n = str.size();
        if (n)
          std::memcpy(p, str.data(), n);
        double ref = 42, dst[] = {17, 42, 19};
        auto expected = reference(p, p + n, ref);
        auto actual = fff::from_chars(p, p + n, dst[1]);
        if (expected.ec != actual.ec || expected.ptr != actual.ptr ||
            std::memcmp(&ref, dst + 1, 8))
          std::abort();
        auto check_hint = [&](auto initial) {
          auto ordinary = initial, hinted = initial;
          auto x = fff::from_chars(p, p + n, ordinary);
          if constexpr (sizeof(initial) == 4) {
            float value = initial;
            auto ref32 = reference(p, p + n, value);
            if (x.ptr != ref32.ptr || x.ec != ref32.ec ||
                std::memcmp(&value, &ordinary, sizeof value))
              std::abort();
          }
          using H = fff::performance_hints;
          constexpr auto flags = H::short_numbers | H::unpredictable_sign;
          auto y = mode == FE_TONEAREST
                       ? fff::from_chars<flags | H::assume_round_to_nearest>(
                             p, p + n, hinted)
                       : fff::from_chars<flags>(p, p + n, hinted);
          if (x.ptr != y.ptr || x.ec != y.ec ||
              std::memcmp(&ordinary, &hinted, sizeof ordinary))
            std::abort();
          for (auto fmt :
               {fff::chars_format::hex, fff::chars_format::javascript,
                fff::chars_format::javascript_sloppy}) {
            ordinary = hinted = initial;
            auto a = fff::from_chars(p, p + n, ordinary, fmt);
            auto b = fff::from_chars_advanced<flags>(p, p + n, hinted,
                                                     fff::parse_options(fmt));
            if (a.ptr != b.ptr || a.ec != b.ec ||
                std::memcmp(&ordinary, &hinted, sizeof ordinary))
              std::abort();
          }
        };
        check_hint(42.);
        check_hint(42.f);
        dst[1] = 42;
        auto c = fff_from_chars_f64(p, p + n, dst + 1);
        if (c.ec != int(expected.ec) || c.ptr != expected.ptr ||
            std::memcmp(&ref, dst + 1, 8))
          std::abort();
        dst[1] = 42;
        auto code = pressure(p, n, dst + 1, a, b);
        if (code != 17 + 3 * 31 + 5 * 47 + 7 * 67 + 11 * 89 + 19 + 37 * 2 +
                        53 * 4 + 71 * 8 + size_t(expected.ptr - p) +
                        unsigned(expected.ec) ||
            dst[0] != 17 || dst[2] != 19 || std::memcmp(&ref, dst + 1, 8) ||
            std::fegetround() != mode)
          std::abort();
        dst[1] = 42;
        if (probe(p, p + n, dst + 1) != expected.ptr ||
            std::memcmp(&ref, dst + 1, 8))
          std::abort();
        count++;
      }
    };
    // Sweep the two sides of the SIMD window, including an exponent
    // after an earlier stop and a short final group with a non-digit.
    for (size_t n = 1; n <= 19; ++n) {
      std::string digits(n, '3');
      for (size_t dot = 0; dot <= n; ++dot) {
        auto s = digits;
        if (dot < n)
          s[dot] = '.';
        for (auto tail : {"e", "E+", "e-", "E1", "e-02", "E+003", "e0004",
                          "e12x", "E1.2", "e01E", "!E3", "..e9"}) {
          check(s + tail);
          check("-" + s + tail);
        }
      }
    }
    // A four-byte load for "1e+7" starts at the first input byte.
    // Corrupt the sign or any digit, including an embedded NUL.
    for (std::string s :
         {"1e+7", "1E-17", "-0.5e+123", "1234567890123456e-9"}) {
      for (size_t i = s.find_first_of("eE") + 1; i < s.size(); ++i) {
        char saved = s[i];
        for (int byte = 0; byte < 256; ++byte) {
          s[i] = char(byte);
          check(s);
        }
        s[i] = saved;
      }
    }
    // Exercise every byte value in the tail after the first 16 bytes.
    // The word can overlap a point at the end of the SIMD prefix.
    for (size_t n = 16; n <= 20; ++n) {
      for (size_t i = 16; i < n; ++i) {
        for (auto prefix : {"1.", "-0.", "123456789012345."}) {
          std::string s(prefix);
          s.resize(n, '7');
          for (int byte = 0; byte < 256; ++byte) {
            s[i] = char(byte);
            check(s);
          }
        }
      }
    }
    for (size_t n = 1; n <= 8; ++n) {
      for (size_t i = 0; i < n; ++i) {
        std::string s(n, '7');
        for (int byte = 0; byte < 256; ++byte) {
          s[i] = char(byte);
          check(s);
        }
      }
    }
    for (size_t n = 0; n <= 48; n++) {
      for (auto sign : {"", "-"}) {
        for (char fill : {'0', '9'}) {
          std::string s = sign + std::string(n, fill);
          check(s);
          for (size_t i = 0; i < s.size(); i++) {
            for (char c : {'.', 'E', ',', char(255), '\0'}) {
              auto copy = s;
              copy[i] = c;
              check(copy);
            }
          }
        }
      }
    }
    for (size_t n = 0; n <= 576; ++n) {
      std::string long_value = "0." + std::string(19 + n, '5');
      check(long_value);
      check(long_value + "e-100");
      check(long_value + ",");
    }
    // The first 19 significant digits fill the mantissa. Exercise every
    // stop position in two full 256-byte blocks and an overlapping tail.
    const std::string prefix = "1." + std::string(18, '2');
    for (size_t n : {63, 64, 65, 127, 128, 129, 255, 256, 257, 543}) {
      std::string s = prefix + std::string(n, '7');
      for (size_t i = prefix.size(); i < s.size(); ++i) {
        for (char stop : {'/', ':', '\0', char(128), char(255)}) {
          s[i] = stop;
          check(s);
        }
        s[i] = '7';
      }
    }
    for (auto s :
         {"1.fffffffffffff8p1023", "-1p-1075", "1p+", "1.00p12", "0xFF", "08",
          "-01", "1e-324", "1e309", "nan", "inf", "-0.0", "-1.23e5", "1.23.45",
          "12345678901234.9", "12.34e-", "2.2250738585072014e-308"})
      check(s);
  }
  std::fesetround(FE_TONEAREST);
  munmap(base, 3 * page);
  std::printf("%zu guarded cases passed\n", count);
}
