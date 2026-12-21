// Standalone decimal tests. Check the result pointer even on overflow.
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <fff/fff.h>
#include <string>
#include <sys/mman.h>
#include <unistd.h>

constexpr bool limits() {
  const char s[] = "-9223372036854775808!";
  int64_t n = 0;
  auto r = fff::from_chars(s, s + sizeof(s) - 1, n);
  return r.ptr == s + 20 && r.ec == std::errc{} && n == INT64_MIN;
}
static_assert(limits());

template <class T> void check(const char *p, const char *end) {
  T a = 42, b = 42;
  auto ref = std::from_chars(p, end, a);
  auto r = fff::from_chars(p, end, b);
  if (r.ptr != ref.ptr || r.ec != ref.ec || a != b)
    std::abort();
  if constexpr (sizeof(T) >= 4) {
    b = 42;
    fff_result c;
    if constexpr (std::is_same_v<T, int64_t>)
      c = fff_from_chars_i64(p, end, &b);
    else if constexpr (std::is_same_v<T, uint64_t>)
      c = fff_from_chars_u64(p, end, &b);
    else if constexpr (std::is_same_v<T, int32_t>)
      c = fff_from_chars_i32(p, end, &b);
    else
      c = fff_from_chars_u32(p, end, &b);
    if (c.ptr != ref.ptr || c.ec != int(ref.ec) || a != b)
      std::abort();
  }
}
int main() {
  size_t page = sysconf(_SC_PAGESIZE);
  auto mem = static_cast<char *>(
      mmap(nullptr, 3 * page, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
  if (mem == MAP_FAILED || mprotect(mem + page, page, PROT_READ | PROT_WRITE))
    return 1;
  size_t count = 0;
  auto guard = [&](const std::string &s) {
    if (s.size() > page)
      std::abort();
    for (char *p : {mem + page, mem + 2 * page - s.size()}) {
      if (!s.empty())
        std::memcpy(p, s.data(), s.size());
      const char *end = p + s.size();
      check<int64_t>(p, end);
      check<uint64_t>(p, end);
      check<int32_t>(p, end);
      check<uint32_t>(p, end);
      check<int16_t>(p, end);
      check<uint16_t>(p, end);
      check<int8_t>(p, end);
      check<uint8_t>(p, end);
      ++count;
    }
  };
  for (auto sign : {"", "-", "+"}) {
    // Include all final-word alignments and the transition to the long path.
    for (size_t n = 0; n <= 32; ++n) {
      std::string s = sign + std::string(n, '7');
      guard(s);
      for (size_t j = 0; j < s.size(); ++j) {
        const char old = s[j];
        for (unsigned c = 0; c < 256; ++c) {
          s[j] = char(c);
          guard(s);
        }
        s[j] = old;
      }
    }
    // Check every short suffix and the overlapping loads at lengths 2 and 3.
    for (int i = 0; i < 1000; ++i) {
      std::string d = std::to_string(i);
      for (size_t width = d.size(); width <= 3; ++width)
        guard(sign + std::string(width - d.size(), '0') + d);
    }
    for (size_t width = 1; width <= 33; ++width) {
      const auto digits = std::string("123456789012345678901234567890123")
                              .substr(0, width);
      for (size_t stop = 0; stop <= width; ++stop) {
        auto s = digits;
        if (stop != width)
          s[stop] = '!';
        guard(sign + s);
        if (*sign == '+') {
          const std::string plus = sign + s;
          int64_t a = 42, b = 42;
          const char *p = plus.data(), *end = p + plus.size();
          auto ref = std::from_chars(p + 1, end, a);
          using F = fff::chars_format;
          auto got = fff::from_chars_advanced(
              p, end, b, fff::parse_options(F::general | F::allow_leading_plus));
          if (got.ec != ref.ec || got.ptr != (stop ? ref.ptr : p) || a != b)
            std::abort();
        }
      }
    }
    for (std::string digits : {"127",
                               "128",
                               "129",
                               "255",
                               "256",
                               "32767",
                               "32768",
                               "65535",
                               "65536",
                               "2147483647",
                               "2147483648",
                               "2147483649",
                               "4294967295",
                               "4294967296",
                               "9223372036854775807",
                               "9223372036854775808",
                               "9223372036854775809",
                               "18446744073709549999",
                               "18446744073709550000",
                               "18446744073709551614",
                               "18446744073709551615",
                               "18446744073709551616",
                               "18446744073709560000",
                               "36893488147419103233",
                               "99999999999999999999"}) {
      for (auto zeros : {0, 1, 2, 4, 8, 16, 19, 20, 21, 64, 1024}) {
        std::string s = sign + std::string(zeros, '0') + digits;
        guard(s);
        guard(s + ",123");
        guard(s + std::string(128, '8'));
        // The standard integer API has no leading plus option.
        if (*sign == '+') {
          using F = fff::chars_format;
          uint64_t x = 42, y = 42;
          auto expected = std::from_chars(s.data() + 1, s.data() + s.size(), x);
          auto got = fff::from_chars_advanced(
              s.data(), s.data() + s.size(), y,
              fff::parse_options(F::general | F::allow_leading_plus));
          if (got.ptr != expected.ptr || got.ec != expected.ec || x != y)
            std::abort();
        }
      }
    }
    for (size_t n = 20; n <= 256; ++n) {
      auto s = sign + std::string(n, '9');
      guard(s);
      guard(s + "!" + std::string(130, '8'));
    }
  }
  munmap(mem, 3 * page);
  std::printf("%zu guarded integer spans passed\n", count);
}
