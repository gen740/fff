template <class T, class C = char>
[[gnu::always_inline]] constexpr from_chars_result_t<C>
from_chars_advanced(const C *p, const C *end, T &out,
                    parse_options_t<C> opt) noexcept {
  if constexpr (std::is_integral_v<T> && sizeof(T) <= 8)
    return detail::integer(p, end, out, opt);
  else {
    static_assert(std::is_same_v<T, double> || std::is_same_v<T, float>);
    return detail::floating(p, end, out, opt);
  }
}
template <class T, class C = char>
  requires(std::is_same_v<T, double> || std::is_same_v<T, float>)
[[gnu::always_inline]] constexpr from_chars_result_t<C>
from_chars(const C *p, const C *end, T &out,
           chars_format f = chars_format::general) noexcept {
  return detail::floating(p, end, out, parse_options_t<C>(f));
}
template <class T, class C = char>
  requires(std::is_integral_v<T> && sizeof(T) <= 8)
[[gnu::always_inline]] constexpr from_chars_result_t<C>
from_chars(const C *p, const C *end, T &out, int base = 10) noexcept {
  return detail::integer(
      p, end, out, parse_options_t<C>(chars_format::general, C('.'), base));
}

template <performance_hints Hints, class T, class C = char>
  requires(std::is_same_v<T, double> || std::is_same_v<T, float>)
[[gnu::always_inline]] constexpr from_chars_result_t<C>
from_chars_advanced(const C *p, const C *end, T &out,
                    parse_options_t<C> opt) noexcept {
  if constexpr ((Hints & performance_hints::short_numbers) !=
                    performance_hints::none &&
                std::is_same_v<C, char>) {
    constexpr bool nearest =
        (Hints & performance_hints::assume_round_to_nearest) !=
        performance_hints::none;
    uint64_t bits;
    if (!std::is_constant_evaluated() && opt.decimal_point == '.' &&
        (opt.format == chars_format::general ||
         opt.format == chars_format::fixed) &&
        fff_detail::fff_short_number(p, end, sizeof(T) == 4, nearest, &bits)) {
      using U = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
      out = std::bit_cast<T>(U(bits));
      return {end, {}};
    }
  }
  return detail::floating(p, end, out, opt, Hints);
}

template <performance_hints Hints, class T, class C = char>
  requires(std::is_same_v<T, double> || std::is_same_v<T, float>)
[[gnu::always_inline]] constexpr from_chars_result_t<C>
from_chars(const C *p, const C *end, T &out,
           chars_format f = chars_format::general) noexcept {
  return from_chars_advanced<Hints>(p, end, out, parse_options_t<C>(f));
}
