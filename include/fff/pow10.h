// Scale an integer directly without parsing a temporary string.
template <class T = double, performance_hints Hints = performance_hints::none,
          class Int>
  requires(is_supported_float_type<T>::value && std::is_integral_v<Int> &&
           sizeof(Int) <= 8)
constexpr T integer_times_pow10(Int input, int exponent) noexcept {
  constexpr bool single = sizeof(T) == 4;
  constexpr bool nearest =
      (Hints & performance_hints::assume_round_to_nearest) !=
      performance_hints::none;
  bool neg = false;
  if constexpr (std::is_signed_v<Int>)
    neg = input < 0;
  uint64_t m = neg ? uint64_t(0) - uint64_t(input) : uint64_t(input);
  constexpr int exact = single ? 10 : 22;
  if (!std::is_constant_evaluated() &&
      m <= (uint64_t(1) << (single ? 24 : 53)) && exponent >= -exact &&
      exponent <= exact && (nearest || fff_detail::fff_nearest())) {
    T x = neg ? -T(m) : T(m);
    return exponent < 0 ? x / T(fff_detail::fff_decimal_powers[-exponent])
                        : x * T(fff_detail::fff_decimal_powers[exponent]);
  }
  auto a = fff_detail::fff_binary<char>(nullptr, nullptr, nullptr, '.', m,
                                        exponent, false, neg, single);
  using U = std::conditional_t<single, uint32_t, uint64_t>;
  return std::bit_cast<T>(U(a.bits));
}

template <performance_hints Hints, class Int>
  requires(std::is_integral_v<Int> && sizeof(Int) <= 8)
constexpr double integer_times_pow10(Int input, int exponent) noexcept {
  return integer_times_pow10<double, Hints>(input, exponent);
}
