namespace detail {
constexpr to_chars_result written(fff_to_result r) noexcept {
  return {r.ptr, r.ec == FFF_EOVERFLOW ? errc::value_too_large : errc(r.ec)};
}
template <class T>
#if defined(__GNUC__)
__attribute__((always_inline))
#endif
constexpr to_chars_result write_integer(char *first, char *last, T x, int base,
                                        bool overwrite) noexcept {
  bool neg = false;
  if constexpr (fff_detail::is_signed_v<T>)
    neg = x < 0;
  uint64_t m = neg ? 0 - uint64_t(x) : uint64_t(x);
  return written(fff_detail::fff_write_integer(first, last, m, neg, base,
                                               sizeof(T) <= 4, overwrite));
}
} // namespace detail
template <class T>
  requires(fff_detail::is_integral_v<T> && !fff_detail::is_same_v<T, bool> &&
           sizeof(T) <= 8)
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
  return detail::written(fff_detail::fff_write_float(
      first, last, fff_detail::to_bits(x), sizeof(T) == 4, false));
}
// On success the caller gives up the unused suffix [result.ptr,last).
// The returned length, error handling and bounds match to_chars.
template <class T>
  requires(fff_detail::is_integral_v<T> && !fff_detail::is_same_v<T, bool> &&
           sizeof(T) <= 8)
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
  return detail::written(fff_detail::fff_write_float(
      first, last, fff_detail::to_bits(x), sizeof(T) == 4, true));
}
