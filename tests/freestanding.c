// Compile this translation unit as both C11 and C++20 without a sysroot.
// The return value is the line of the first failed check, or zero.
#ifdef __cplusplus
#include <fff/fff.h>
#else
#include <fff/fff_c.h>
#endif

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition))                                                          \
      return __LINE__;                                                         \
  } while (0)
#define END(text) ((text) + sizeof(text) / sizeof((text)[0]) - 1)

#ifdef __cplusplus
static_assert(
    fff::is_supported_integer_type<const volatile unsigned long>::value);
static_assert(!fff::is_supported_integer_type<double>::value);
static_assert(fff::is_supported_char_type<char8_t>::value);
static_assert(fff::integer_times_pow10(-125, -2) == -1.25);
static_assert([] {
  const char16_t s[] = u"-12,5";
  double x = 0;
  auto r = fff::from_chars_advanced(
      s, END(s), x,
      fff::parse_options_t<char16_t>(fff::chars_format::general, u','));
  char dst[5];
  auto w = fff::to_chars(dst, dst + sizeof dst, x);
  return r && r.ptr == END(s) && x == -12.5 && w && w.ptr == dst + 5 &&
         dst[0] == '-' && dst[3] == '.' && dst[4] == '5';
}());
extern "C"
#endif
int fff_test(void) {
  static const char decimal[] = "-12.375,42";
  static const char midpoint[] =
      "1.00000000000000011102230246251565404236316680908203125";
  static const char min[] = "-9223372036854775808";
  static const char overflow[] = "18446744073709551616";
  static const char invalid[] = "x";
  char dst[32];
  double d = 0;
  float f = 0;
  int64_t i = 0;
  uint64_t u = 7;
  fff_result r = fff_from_chars_f64(decimal, END(decimal), &d);
  CHECK(!r.ec && r.ptr == decimal + 7 && d == -12.375);
  r = fff_from_chars_f64(invalid, END(invalid), &d);
  CHECK(r.ec == FFF_EINVAL && r.ptr == invalid && d == -12.375);
  r = fff_from_chars_f64(midpoint, END(midpoint), &d);
  CHECK(!r.ec && r.ptr == END(midpoint) && d == 1);
  r = fff_from_chars_f32(decimal, END(decimal), &f);
  CHECK(!r.ec && r.ptr == decimal + 7 && f == -12.375f);
  r = fff_from_chars_i64(min, END(min), &i);
  CHECK(!r.ec && r.ptr == END(min) && i == INT64_MIN);
  r = fff_from_chars_u64(overflow, END(overflow), &u);
  CHECK(r.ec == FFF_ERANGE && r.ptr == END(overflow) && u == 7);

  dst[0] = dst[7] = '!';
  fff_to_result w = fff_to_chars_i64(dst, dst + 19, i);
  CHECK(w.ec == FFF_EOVERFLOW && w.ptr == dst + 19 && dst[0] == '!');
  w = fff_to_chars_f32(dst, dst + sizeof dst, f);
  CHECK(!w.ec && w.ptr == dst + 7 && *w.ptr == '!');
  for (int j = 0; j < 7; ++j)
    CHECK(dst[j] == decimal[j]);
  w = fff_to_chars_overwrite_f64(dst, dst + sizeof dst, d);
  CHECK(!w.ec && w.ptr == dst + 1 && dst[0] == '1');

#ifdef __cplusplus
  using H = fff::performance_hints;
  using E = fff::errc;
  static const char huge[] = "1e999";
  static const char hex[] = "1.8p+1";
  static const char max[] = "18446744073709551615";
  auto a = fff::from_chars<H::short_numbers>(decimal, decimal + 7, f);
  CHECK(a && a.ptr == decimal + 7 && f == -12.375f);
  CHECK(fff::from_chars(huge, END(huge), d).ec == E::result_out_of_range);
  CHECK(fff::from_chars(invalid, END(invalid), d).ec == E::invalid_argument);
  CHECK(fff::from_chars(hex, END(hex), d, fff::chars_format::hex) && d == 3);
  auto n = fff::parse_number_string<false>(midpoint, END(midpoint),
                                           fff::parse_options{});
  CHECK(n.valid && n.too_many_digits && fff::from_chars_advanced(n, d) &&
        d == 1);
  CHECK(fff::from_chars(max, END(max), u) && u == UINT64_MAX);
  CHECK(fff::from_chars(min, END(min), i) && i == INT64_MIN);
  CHECK(fff::to_chars(dst, dst + 1, i).ec == E::value_too_large);
  auto b = fff::to_chars_overwrite(dst, dst + sizeof dst, u, 16);
  CHECK(b && b.ptr == dst + 16 && dst[0] == 'f' && dst[15] == 'f');
  CHECK(fff::to_chars(dst, dst + sizeof dst, f) && dst[0] == '-');
#endif
  return 0;
}
