#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <system_error>
#include <type_traits>

#include "fff_c.h"
namespace fff {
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
  std::errc ec;
  constexpr explicit operator bool() const noexcept {
    return ec == std::errc{};
  }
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
struct is_supported_float_type : std::bool_constant<std::is_same_v<T, float> ||
                                                    std::is_same_v<T, double>> {
};
template <class T> struct is_supported_integer_type : std::is_integral<T> {};
template <class C>
struct is_supported_char_type
    : std::bool_constant<
          std::is_same_v<C, char> || std::is_same_v<C, wchar_t> ||
          std::is_same_v<C, char8_t> || std::is_same_v<C, char16_t> ||
          std::is_same_v<C, char32_t>> {};
namespace detail {
constexpr chars_format effective_format(chars_format f) noexcept {
#ifdef FFF_DEFAULT_PLUS
  f |= chars_format::allow_leading_plus;
#endif
#ifdef FFF_DEFAULT_SKIP_SPACE
  f |= chars_format::skip_white_space;
#endif
  return f;
}
template <class T, class C>
[[gnu::always_inline]] constexpr from_chars_result_t<C>
floating(const C *p, const C *end, T &out, parse_options_t<C> opt,
         performance_hints hints = performance_hints::none) {
  using U = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
  auto a = fff_detail::fff_floating(p, end, sizeof(T) == 4,
                                    unsigned(effective_format(opt.format)),
                                    opt.decimal_point, unsigned(hints));
  if (a.ec != EINVAL)
    out = std::bit_cast<T>(U(a.bits));
  return {a.ptr, std::errc(a.ec)};
}
template <class T, class C>
[[gnu::always_inline]] constexpr from_chars_result_t<C>
integer(const C *p, const C *end, T &out, parse_options_t<C> opt) {
  auto a = fff_detail::fff_integer(p, end, (std::numeric_limits<T>::max)(),
                                   std::is_signed_v<T>, opt.base,
                                   unsigned(effective_format(opt.format)));
  if (!a.ec)
    out = T(a.bits);
  return {a.ptr, std::errc(a.ec)};
}
} // namespace detail
struct to_chars_result {
  char *ptr;
  std::errc ec;
  constexpr explicit operator bool() const noexcept {
    return ec == std::errc{};
  }
};
namespace detail {
constexpr to_chars_result written(fff_to_result r) noexcept {
  return {r.ptr,
          r.ec == EOVERFLOW ? std::errc::value_too_large : std::errc(r.ec)};
}
template <class T>
#if defined(__GNUC__)
__attribute__((always_inline))
#endif
constexpr to_chars_result write_integer(char *first, char *last, T x, int base,
                                        bool overwrite) noexcept {
  bool neg = false;
  if constexpr (std::is_signed_v<T>)
    neg = x < 0;
  uint64_t m = neg ? 0 - uint64_t(x) : uint64_t(x);
  return written(fff_detail::fff_write_integer(first, last, m, neg, base,
                                               sizeof(T) <= 4, overwrite));
}
} // namespace detail
template <class T>
  requires(std::is_integral_v<T> && !std::is_same_v<T, bool> && sizeof(T) <= 8)
#if defined(__GNUC__)
__attribute__((always_inline))
#endif
constexpr to_chars_result to_chars(char *first, char *last, T x,
                                   int base = 10) noexcept {
  return detail::write_integer(first, last, x, base, false);
}
template <class T>
  requires is_supported_float_type<T>::value
#if defined(__GNUC__)
__attribute__((always_inline))
#endif
constexpr to_chars_result to_chars(char *first, char *last, T x) noexcept {
  using U = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
  return detail::written(fff_detail::fff_write_float(
      first, last, std::bit_cast<U>(x), sizeof(T) == 4, false));
}
// On success the caller gives up the unused suffix [result.ptr,last).
// The returned length, error handling and bounds match to_chars.
template <class T>
  requires(std::is_integral_v<T> && !std::is_same_v<T, bool> && sizeof(T) <= 8)
#if defined(__GNUC__)
__attribute__((always_inline))
#endif
constexpr to_chars_result to_chars_overwrite(char *first, char *last, T x,
                                             int base = 10) noexcept {
  return detail::write_integer(first, last, x, base, true);
}
template <class T>
  requires is_supported_float_type<T>::value
#if defined(__GNUC__)
__attribute__((always_inline))
#endif
constexpr to_chars_result to_chars_overwrite(char *first, char *last,
                                             T x) noexcept {
  using U = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
  return detail::written(fff_detail::fff_write_float(
      first, last, std::bit_cast<U>(x), sizeof(T) == 4, true));
}
#include "api.h"
#include "parsed.h"
#include "pow10.h"
} // namespace fff
