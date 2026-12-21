// Build with -Icompat -Iinclude and without the benchmark reference headers.
#include <cstdlib>
#include <cstring>
#include <fast_float/fast_float.h>
#include <limits>

using H = fast_float::performance_hints;
using F = fast_float::chars_format;
constexpr auto hints =
    H::unpredictable_sign | H::assume_round_to_nearest | H::short_numbers;

template <class C> constexpr bool check() {
  constexpr C text[] = {'-', '2', '.', '5', '0', '!'};
  double x = 0;
  auto r = fast_float::from_chars<hints>(text, text + 5, x);
  if (!r || x != -2.5 || r.ptr != text + 5)
    return false;
  auto options = fast_float::parse_options_t<C>(F::fixed);
  float y = 0;
  auto a = fast_float::from_chars_advanced<hints>(text, text + 6, y, options);
  if (!a || a.ptr != text + 5 || y != -2.5f)
    return false;
  auto s = fast_float::parse_number_string<false>(text, text + 6, options);
  if (!s.valid || !s.negative || s.integer.len() != 1 ||
      s.fraction.len() != 2 || s.mantissa != 250 || s.exponent != -2 ||
      s.lastmatch != text + 5)
    return false;
  x = 0;
  auto t = fast_float::from_chars_advanced(s, x);
  return t && t.ptr == text + 5 && x == -2.5;
}
static_assert(check<char>() && check<wchar_t>() && check<char8_t>() &&
              check<char16_t>() && check<char32_t>());
static_assert(fast_float::integer_times_pow10<float, hints>(-125, -2) ==
              -1.25f);
static_assert(fast_float::integer_times_pow10<hints>(125, -2) == 1.25);
static_assert(fast_float::integer_times_pow10(INT64_MIN, 0) == -0x1p63);
static_assert(fast_float::integer_times_pow10(UINT64_MAX, 0) == 0x1p64);
static_assert(fast_float::integer_times_pow10(9007199254740993ULL, 0) ==
              0x1p53);
static_assert(fast_float::integer_times_pow10(5, -324) ==
              std::numeric_limits<double>::denorm_min());
static_assert(fast_float::integer_times_pow10(1, INT32_MIN) == 0.0);
static_assert(fast_float::integer_times_pow10(1, INT32_MAX) ==
              std::numeric_limits<double>::infinity());
static_assert(fast_float::integer_times_pow10(0, INT32_MAX) == 0);
constexpr bool hex() {
  constexpr char text[] = "-1.8p+1?";
  double d = 0;
  auto r = fast_float::from_chars<hints>(text, text + 8, d, F::hex);
  return r && r.ptr == text + 7 && d == -3;
}
static_assert(hex());
constexpr bool exponent_error() {
  constexpr char incomplete[] = "1+2";
  auto r = fast_float::parse_number_string<false>(
      incomplete, incomplete + 3, fast_float::parse_options(F::scientific));
  return !r.valid &&
         r.error == fast_float::parse_error::missing_exponential_part &&
         r.lastmatch == incomplete + 1;
}
static_assert(exponent_error());

int main() {
  for (auto text : {"0", "1", "2", "-1"}) {
    bool v = false;
    auto r = fast_float::from_chars(text, text + std::strlen(text), v);
    if (bool(r) != (*text == '1' || *text == '0') || v != (*text == '1'))
      std::abort();
  }
  const char s[] = "1.00000000000000011102230246251565404236316680908203125";
  auto p = fast_float::parse_number_string<false>(s, s + sizeof(s) - 1,
                                                  fast_float::parse_options{});
  double n = 0;
  if (!p.too_many_digits || !fast_float::from_chars_advanced(p, n) || n != 1.0)
    std::abort();
}
