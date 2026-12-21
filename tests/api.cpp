#include <cstdlib>
#include <cstring>
#include <fff/fff.h>
#include <string_view>

using F = fff::chars_format;
constexpr auto short_hint = fff::performance_hints::short_numbers;
template <class C> constexpr bool check() {
  constexpr C s[] = {'-', '1', '2', '.', '5', '!'};
  double v = 0;
  static_assert(noexcept(fff::from_chars(s, s + 6, v)));
  auto r = fff::from_chars(s, s + 6, v);
  if (r.ptr != s + 5 || r.ec != std::errc{} || v != -12.5)
    return false;
  float f = 0;
  auto t = fff::from_chars_advanced(s, s + 6, f, fff::parse_options_t<C>{});
  if (t.ptr != s + 5 || t.ec != std::errc{} || f != -12.5f)
    return false;
  static_assert(noexcept(fff::from_chars<short_hint>(s, s + 5, f)));
  f = 0;
  auto h = fff::from_chars<short_hint>(s, s + 5, f);
  if (h.ptr != s + 5 || h.ec != std::errc{} || f != -12.5f)
    return false;
  int n = 0;
  auto i = fff::from_chars(s, s + 6, n, 16);
  return i.ptr == s + 3 && i.ec == std::errc{} && n == -18;
}
static_assert(check<char>() && check<char8_t>() && check<char16_t>() &&
              check<char32_t>() && check<wchar_t>());
template <class T>
void check_value(std::string_view s, fff::parse_options options, T expected,
                 size_t n, std::errc ec = {}) {
  T x = 37;
  auto p = s.data(), end = p + s.size();
  static_assert(noexcept(fff::from_chars_advanced(p, end, x, options)));
  auto y = fff::from_chars_advanced(p, end, x, options);
  if (y.ptr != p + n || y.ec != ec || std::memcmp(&expected, &x, sizeof x))
    std::abort();
  if constexpr (std::is_floating_point_v<T>) {
    x = 37;
    auto h = fff::from_chars_advanced<short_hint>(p, end, x, options);
    if (h.ptr != p + n || h.ec != ec || std::memcmp(&expected, &x, sizeof x))
      std::abort();
  }
}
int main() {
  check_value("+1", fff::parse_options(F::json | F::allow_leading_plus), 37., 0,
              std::errc::invalid_argument);
  check_value("+1",
              fff::parse_options(F::json_or_infnan | F::allow_leading_plus),
              37., 0, std::errc::invalid_argument);
  check_value(".5", fff::parse_options(F::javascript), 0.5, 2);
  check_value("5.e3", fff::parse_options(F::javascript), 5000., 4);
  check_value("08", fff::parse_options(F::javascript), 37., 0,
              std::errc::invalid_argument);
  check_value("08", fff::parse_options(F::javascript_sloppy), 8., 2);
  check_value("077", fff::parse_options(F::javascript_sloppy), 37., 0,
              std::errc::invalid_argument);
  check_value("1,8p+2", fff::parse_options(F::hex, ','), 6., 6);
  check_value("0x1p2", fff::parse_options(F::hex), 0., 1);
  check_value("1P+", fff::parse_options(F::hex), 1., 1);
  check_value("1P+", fff::parse_options(F::hex | F::scientific), 37., 0,
              std::errc::invalid_argument);
  check_value("1P2", fff::parse_options(F::hex | F::fixed), 1., 1);
  check_value("1p-1075", fff::parse_options(F::hex), 0., 7,
              std::errc::result_out_of_range);
  check_value("1p-1074", fff::parse_options(F::hex), 0x1p-1074, 7);
  check_value("-1p-150", fff::parse_options(F::hex), -0.f, 7,
              std::errc::result_out_of_range);
  check_value("16777217", fff::parse_options{}, 16777216.f, 8);
  check_value("16777219", fff::parse_options{}, 16777220.f, 8);
  check_value("-.0", fff::parse_options(F::fixed), -0.f, 3);
  check_value("-.123456", fff::parse_options{}, -0.123456, 8);
  check_value("12.5", fff::parse_options(F::general, ','), 12., 2);
  check_value("12.5", fff::parse_options(F::scientific), 37., 0,
              std::errc::invalid_argument);
  check_value("  +12,5!",
              fff::parse_options(F::general | F::skip_white_space |
                                     F::allow_leading_plus,
                                 ','),
              12.5, 7);
  check_value("12D+2", fff::parse_options(F::fortran), 1200., 5);
  check_value("12-2", fff::parse_options(F::fortran), 0.12, 4);
  check_value("1e+", fff::parse_options(F::scientific), 37., 0,
              std::errc::invalid_argument);
  check_value("1e+", fff::parse_options(F::general), 1., 1);
  check_value("-0.0", fff::parse_options{}, -0., 4);
  for (auto s : {"00", "1.", ".1", "nan", "inf", "-01"})
    check_value(s, fff::parse_options(F::json), 37., 0,
                std::errc::invalid_argument);
  check_value("12a34", fff::parse_options{}, 12, 2);
  check_value("12e3", fff::parse_options{}, 12, 2);
  check_value("12e3", fff::parse_options{}, 12000., 4);
  check_value("-1,234,567.89e+10", fff::parse_options{}, -1.0, 2);
  check_value("12,3456,7890", fff::parse_options{}, 12, 2);
  check_value("-2147483648", fff::parse_options{}, INT32_MIN, 11);
  check_value("18446744073709551615", fff::parse_options{}, UINT64_MAX, 20);
  check_value("18446744073709551616", fff::parse_options{}, uint64_t(37), 20,
              std::errc::result_out_of_range);
  for (int b = 2; b <= 36; b++)
    check_value("10!", fff::parse_options(F::general, '.', b), b, 2);
}
