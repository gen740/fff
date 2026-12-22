// Internal C++20 language facilities used by both entry headers.
#ifndef FFF_NO_STD
#include <bit>
#include <limits>
#include <type_traits>
#endif

namespace fff_detail {
#ifdef FFF_NO_STD
template <bool B> struct bool_constant {
  static constexpr bool value = B;
  using value_type = bool;
  using type = bool_constant;
  constexpr operator bool() const noexcept { return B; }
  constexpr bool operator()() const noexcept { return B; }
};

template <class T, class U> inline constexpr bool is_same_v = false;
template <class T> inline constexpr bool is_same_v<T, T> = true;

template <class T>
inline constexpr bool is_integral_v =
    is_same_v<T, bool> || is_same_v<T, char> || is_same_v<T, signed char> ||
    is_same_v<T, unsigned char> || is_same_v<T, char8_t> ||
    is_same_v<T, char16_t> || is_same_v<T, char32_t> || is_same_v<T, wchar_t> ||
    is_same_v<T, short> || is_same_v<T, unsigned short> || is_same_v<T, int> ||
    is_same_v<T, unsigned> || is_same_v<T, long> ||
    is_same_v<T, unsigned long> || is_same_v<T, long long> ||
    is_same_v<T, unsigned long long>;
template <class T>
inline constexpr bool is_integral_v<const T> = is_integral_v<T>;
template <class T>
inline constexpr bool is_integral_v<volatile T> = is_integral_v<T>;
template <class T>
inline constexpr bool is_integral_v<const volatile T> = is_integral_v<T>;

template <class T> using is_integral = bool_constant<is_integral_v<T>>;
template <class T> inline constexpr bool is_signed_v = T(-1) < T(0);
template <class T> constexpr uint64_t integer_max() noexcept {
  if constexpr (is_same_v<T, bool>)
    return 1;
  // The supported freestanding targets use 8-bit bytes and no padding bits.
  return UINT64_MAX >> (64 - 8 * sizeof(T) + is_signed_v<T>);
}
constexpr bool is_constant_evaluated() noexcept {
  return __builtin_is_constant_evaluated();
}
template <class To, class From> constexpr To bit_cast(From value) noexcept {
  return __builtin_bit_cast(To, value);
}
#else
using std::bit_cast;
using std::bool_constant;
using std::is_constant_evaluated;
using std::is_integral;
using std::is_integral_v;
using std::is_same_v;
using std::is_signed_v;
template <class T> constexpr uint64_t integer_max() noexcept {
  return (std::numeric_limits<T>::max)();
}
#endif

template <class T> constexpr T from_bits(uint64_t bits) noexcept {
  if constexpr (sizeof(T) == 4)
    return bit_cast<T>(uint32_t(bits));
  else
    return bit_cast<T>(bits);
}
template <class T> constexpr auto to_bits(T value) noexcept {
  if constexpr (sizeof(T) == 4)
    return bit_cast<uint32_t>(value);
  else
    return bit_cast<uint64_t>(value);
}
} // namespace fff_detail
