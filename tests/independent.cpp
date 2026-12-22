// Independent decimal grammar and libc conversion checks for the default API.
// No generated input contains hex, NaN, whitespace, leading plus or inf.
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fff/fff.h>
#include <random>
#include <string>

template <class T> void test(std::string s) {
  char *stop;
  T ref;
  if constexpr (sizeof(T) == 4)
    ref = std::strtof(s.c_str(), &stop);
  else
    ref = std::strtod(s.c_str(), &stop);
  T x = 37;
  auto r = fff::from_chars(s.data(), s.data() + s.size(), x);
  std::errc expected{};
  if (stop == s.data()) {
    ref = 37;
    expected = std::errc::invalid_argument;
  } else if (!std::isfinite(ref))
    expected = std::errc::result_out_of_range;
  else if (ref == 0) {
    for (auto p = s.data(); p < stop && *p != 'e' && *p != 'E'; ++p)
      if (*p >= '1' && *p <= '9')
        expected = std::errc::result_out_of_range;
  }
  if (r.ptr != stop || r.ec != expected || std::memcmp(&x, &ref, sizeof x)) {
    std::fprintf(stderr, "seed 3791 %s %a vs %a\n", s.c_str(), double(x),
                 double(ref));
    std::abort();
  }
}
template <class T> void integer(std::mt19937_64 &rng) {
  T x = T(rng());
  char buf[96];
  int base = (rng() & 1) ? 10 : 2 + rng() % 35;
  auto end = std::to_chars(buf, buf + sizeof buf, x, base).ptr;
  if (rng() % 3 == 0)
    *end++ = '0';
  *end++ = '!';
  T a = 17, b = 17;
  auto left = std::from_chars(buf, end, a, base);
  auto right = fff::from_chars(buf, end, b, base);
  if (left.ptr != right.ptr || left.ec != right.ec || a != b)
    std::abort();
}
int main() {
  // Exact halfway cases and near misses at the 13-byte prefix limit.
  for (auto text :
       {"16777217", "16777219", "8388608.5", "8388609.5", "-0.0000000000",
        "0.50033852458", "0.50014975667", "1.00018876791", "1.00029951334"}) {
    test<float>(text);
    test<float>(std::string(text) + "!E+9");
  }
  // Both longer inputs would round to the wrong neighbor via binary64.
  // In [0.5, 1) the integer significand is round_even(decimal * 2^24).
  auto check_bits = [](std::string text, uint32_t bits) {
    float value = 0;
    auto end = text.data() + text.size();
    auto r = fff::from_chars(text.data(), end, value);
    if (!r || r.ptr != end || std::bit_cast<uint32_t>(value) != bits)
      std::abort();
  };
  check_bits("0.50002321600914", 0x3f000185);
  check_bits("0.50003781914711", 0x3f00027b);
  std::mt19937_64 rng(3791);
  for (int i = 0; i < 300000; i++) {
    std::string s = rng() % 2 ? "-" : "";
    int count = rng() % 28;
    int dot = rng() % (count + 2);
    for (int j = 0; j <= count; j++) {
      if (j == dot)
        s += '.';
      if (j != count)
        s += char('0' + rng() % 10);
    }
    if (rng() % 4) {
      s += (rng() % 2 ? "e" : "E");
      if (rng() % 2)
        s += rng() % 2 ? "+" : "-";
      if (rng() % 7)
        s += std::to_string(rng() % 450);
    }
    if (rng() % 2)
      s += ",1234567890123456789";
    if (!s.empty() && rng() % 4 == 0)
      s[rng() % s.size()] = '#';
    test<double>(s);
    test<float>(s);
    integer<int64_t>(rng);
    integer<uint64_t>(rng);
    integer<int32_t>(rng);
    integer<uint32_t>(rng);
  }
  std::puts("300000 decimal pairs and 1200000 integer cases passed");
}
