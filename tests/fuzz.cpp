#include "fuzz_inputs.h"
#include "oracle.h"
#include <cfenv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fff/fff.h>
#include <memory>
#include <random>
#include <string>

template <class T, class... Args>
void compare(const char *p, size_t len, Args... args) {
  T a = 42, b = 42;
  auto x = reference(p, p + len, a, args...);
  auto y = fff::from_chars(p, p + len, b, args...);
  if constexpr (std::is_floating_point_v<T>) {
    T c = 42;
    auto z = fff::from_chars<fff::performance_hints::short_numbers>(p, p + len,
                                                                    c, args...);
    if (y.ec != z.ec || y.ptr != z.ptr || std::memcmp(&b, &c, sizeof b)) {
      std::fprintf(stderr, "short_numbers mismatch (%zu bytes): ", len);
      for (size_t i = 0; i < len; i++)
        std::fprintf(stderr, "%02x", unsigned((unsigned char)p[i]));
      std::abort();
    }
  }
  if (x.ec != y.ec || x.ptr != y.ptr || std::memcmp(&a, &b, sizeof a)) {
    std::fprintf(
        stderr,
        "Mismatch (seed 740, rounding %d, %zu bytes, offsets %td vs %td): ",
        std::fegetround(), len, x.ptr - p, y.ptr - p);
    for (size_t i = 0; i < len; i++)
      std::fprintf(stderr, "%02x", unsigned((unsigned char)p[i]));
    std::abort();
  }
}
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  auto p = reinterpret_cast<const char *>(data);
  if (size) {
    compare<double>(p, size);
    compare<double>(p, size, fff::chars_format::json);
    compare<float>(p, size);
    compare<int64_t>(p, size);
    compare<uint64_t>(p, size, 16);
  }
  return 0;
}
#ifndef FFF_LIBFUZZER
// Require the parser to stop at the exact byte, including an embedded NUL.
// The exponent in the floating prefix rules out a second point or exponent.
template <class T> void check_stops(const std::string &prefix) {
  std::string s = prefix + "?12345678901234567890";
  for (unsigned byte = 0; byte < 256; ++byte) {
    if (byte >= '0' && byte <= '9')
      continue;
    s[prefix.size()] = char(byte);
    T value = 42;
    auto r = fff::from_chars(s.data(), s.data() + s.size(), value);
    if (r.ec != std::errc{} || r.ptr != s.data() + prefix.size() ||
        value != 7) {
      std::fprintf(stderr, "Failed to stop at byte %02x after %s\n", byte,
                   prefix.c_str());
      std::abort();
    }
  }
}

int main(int argc, char **argv) {
  size_t count = argc > 1 ? std::stoull(argv[1]) : 1000000;
  size_t offset = 0;
  auto test = [&](const std::string &s) {
    // Exact allocation so ASan can see even a one-byte overread.
    std::unique_ptr<char[]> a(new char[s.size() + offset + 1]);
    auto p = a.get() + offset + 1;
    offset = (offset + 1) % 32;
    std::memcpy(p, s.data(), s.size());
    compare<double>(p, s.size());
    for (auto fmt : {fff::chars_format::fixed, fff::chars_format::scientific,
                     fff::chars_format::fortran})
      compare<double>(p, s.size(), fmt);
    LLVMFuzzerTestOneInput(reinterpret_cast<uint8_t *>(p), s.size());
  };
#ifdef __wasm__
  for (int rounding : {FE_TONEAREST}) {
#else
  for (int rounding : {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO}) {
#endif
    if (std::fesetround(rounding))
      return 1;
    for (auto s : {"",
                   "-",
                   "-0",
                   "-0.",
                   ".5",
                   "1.",
                   "1..3",
                   "-123.45",
                   "0.1",
                   "1e",
                   "-inf",
                   "nan(123)",
                   "1e309",
                   "-1e-400",
                   "5e-324",
                   "1.7976931348623157e308",
                   "9007199254740993",
                   "1.00000000000000011102230246251565404236316680908203125",
                   "2.2250738585072014e-308",
                   "2.4703282292062327e-324"}) {
      test(s);
      test(std::string(s) + "!1234567890123456789");
    }
  }
  std::fesetround(FE_TONEAREST);
  for (int n = 1; n <= 22; n++)
    for (int dot = 0; dot <= n; dot++)
      for (auto sign : {"", "-"}) {
        std::string s(n, '9');
        s.insert(dot, ".");
        test(sign + s);
        test(sign + s + "!1234567890123456");
      }
  auto before = [](size_t i, const std::string &s) {
    if (i % 2 == 0 && s.size() >= 4 && s.size() <= 15 &&
        s.find_first_of("eE") == std::string::npos) {
      char *end;
      double ref = std::strtod(s.c_str(), &end), v = 42;
      auto r = fff::from_chars(s.data(), s.data() + s.size(), v);
      if (end == s.data() + s.size() && (r.ptr != end || r.ec != std::errc{} ||
                                         std::memcmp(&v, &ref, sizeof v))) {
        std::fprintf(stderr, "strtod seed 740: %s", s.c_str());
        std::abort();
      }
    }
  };
  fuzz_inputs(count, before, test);
  // Stress long runs separately, after the input sequence shared with timing.
  const std::string nines(2048, '9');
  test("0." + nines);
  test("-5.." + nines);
  test(nines + "!");
  for (size_t n = 0; n <= 64; ++n) {
    std::string zeros(n, '0');
    check_stops<int64_t>(zeros + "7");
    check_stops<float>(zeros + "7.0e0");
    check_stops<double>(zeros + "7.0e0");
  }
  const char16_t input[] = u"12,25";
  double x;
  auto r = fff::from_chars_advanced(
      input, input + 5, x,
      fff::parse_options_t<char16_t>(fff::chars_format::general, u','));
  if (r.ec != std::errc{} || r.ptr != input + 5 || x != 12.25)
    return 1;
  std::printf("%zu randomized inputs + edge cases passed\n", count);
}
#endif
