#pragma once

#ifndef FFF_NO_STD
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <system_error>
#include <type_traits>
#endif

#include "fff_c.h"

namespace fff {

#ifdef FFF_NO_STD
enum class errc {
  invalid_argument = FFF_EINVAL,
  result_out_of_range = FFF_ERANGE,
  value_too_large = FFF_EOVERFLOW
};
#else
using errc = std::errc;
#endif

enum class performance_hints : uint64_t {
  none = 0,
  unpredictable_sign = FFF_UNPREDICTABLE_SIGN,
  assume_round_to_nearest = FFF_ASSUME_NEAREST,
  short_numbers = 1 << 2
};
constexpr performance_hints operator|(performance_hints a,
                                      performance_hints b) noexcept {
  return performance_hints(uint64_t(a) | uint64_t(b));
}
constexpr performance_hints operator&(performance_hints a,
                                      performance_hints b) noexcept {
  return performance_hints(uint64_t(a) & uint64_t(b));
}
constexpr performance_hints &operator|=(performance_hints &a,
                                        performance_hints b) noexcept {
  return a = a | b;
}
constexpr performance_hints &operator&=(performance_hints &a,
                                        performance_hints b) noexcept {
  return a = a & b;
}
enum class chars_format : uint64_t {
  scientific = 1,
  fixed = 4,
  hex = 8,
  no_infnan = 16,
  general = 5,
  json = 53,
  json_or_infnan = 37,
  fortran = 69,
  allow_leading_plus = 128,
  skip_white_space = 256,
  javascript = FFF_JAVASCRIPT,
  javascript_sloppy = FFF_JAVASCRIPT_SLOPPY
};
constexpr chars_format operator|(chars_format a, chars_format b) noexcept {
  return chars_format(uint64_t(a) | uint64_t(b));
}
constexpr chars_format operator&(chars_format a, chars_format b) noexcept {
  return chars_format(uint64_t(a) & uint64_t(b));
}
constexpr chars_format &operator|=(chars_format &a, chars_format b) noexcept {
  return a = a | b;
}
constexpr chars_format &operator&=(chars_format &a, chars_format b) noexcept {
  return a = a & b;
}
constexpr chars_format operator~(chars_format f) noexcept {
  return chars_format(~uint64_t(f));
}
constexpr chars_format operator^(chars_format a, chars_format b) noexcept {
  return chars_format(uint64_t(a) ^ uint64_t(b));
}
constexpr chars_format &operator^=(chars_format &a, chars_format b) noexcept {
  return a = a ^ b;
}
template <class C> struct from_chars_result_t {
  const C *ptr;
  errc ec;
  constexpr explicit operator bool() const noexcept { return ec == errc{}; }
};
using from_chars_result = from_chars_result_t<char>;
template <class C> struct parse_options_t {
  chars_format format;
  C decimal_point;
  int base;
  constexpr explicit parse_options_t(chars_format f = chars_format::general,
                                     C d = C('.'), int b = 10)
      : format(f), decimal_point(d), base(b) {}
};
using parse_options = parse_options_t<char>;
template <class T>
struct is_supported_float_type
    : fff_detail::bool_constant<fff_detail::is_same_v<T, float> ||
                                fff_detail::is_same_v<T, double>> {};
template <class T>
struct is_supported_integer_type : fff_detail::is_integral<T> {};
template <class C>
struct is_supported_char_type
    : fff_detail::bool_constant<fff_detail::is_same_v<C, char> ||
                                fff_detail::is_same_v<C, wchar_t> ||
                                fff_detail::is_same_v<C, char8_t> ||
                                fff_detail::is_same_v<C, char16_t> ||
                                fff_detail::is_same_v<C, char32_t>> {};

struct to_chars_result {
  char *ptr;
  errc ec;
  constexpr explicit operator bool() const noexcept { return ec == errc{}; }
};

#include "detail/cpp/from_chars.h"
#include "detail/cpp/to_chars.h"
#include "detail/cpp/parsed.h"
#include "detail/cpp/pow10.h"

} // namespace fff
