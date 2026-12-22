// Public two-stage decimal API. Spans borrow storage from the caller.
template <class T> struct span {
  const T *ptr = nullptr;
  size_t length = 0;
  constexpr span() = default;
  constexpr span(const T *p, size_t n) : ptr(p), length(n) {}
  constexpr size_t len() const noexcept { return length; }
  constexpr const T &operator[](size_t i) const noexcept { return ptr[i]; }
};

enum class parse_error {
  no_error,
  missing_integer_after_sign,
  missing_integer_or_dot_after_sign,
  leading_zeros_in_integer_part,
  no_digits_in_integer_part,
  no_digits_in_fractional_part,
  no_digits_in_mantissa,
  missing_exponential_part,
  legacy_octal_integer_part
};
template <class C> struct parsed_number_string_t {
  int64_t exponent = 0;
  uint64_t mantissa = 0;
  const C *lastmatch = nullptr;
  parse_error error = parse_error::no_error;
  bool negative = false, valid = false, too_many_digits = false;
  span<const C> integer, fraction;
};
using byte_span = span<const char>;
using parsed_number_string = parsed_number_string_t<char>;

template <bool Json, class C>
constexpr parsed_number_string_t<C>
parse_number_string(const C *p, const C *end, parse_options_t<C> opt,
                    bool store_spans = true) noexcept {
  using E = parse_error;
  using F = chars_format;
  opt.format = detail::effective_format(opt.format);
  auto has = [&](F flag) { return (opt.format & flag) != F(0); };
  auto fail = [](const C *at, E error) {
    return parsed_number_string_t<C>{.lastmatch = at,
                                     .error = error,
                                     .integer = {nullptr, 0},
                                     .fraction = {nullptr, 0}};
  };
  parsed_number_string_t<C> r;
  if (p == end)
    return fail(p,
                Json ? E::no_digits_in_integer_part : E::no_digits_in_mantissa);
  r.negative = *p == '-';
  if (r.negative || (!Json && *p == '+' && has(F::allow_leading_plus))) {
    ++p;
    if (p == end)
      return fail(p, E::missing_integer_or_dot_after_sign);
    if (!fff_detail::fff_digit(*p)) {
      if (Json)
        return fail(p, E::missing_integer_after_sign);
      if (*p != opt.decimal_point)
        return fail(p, E::missing_integer_or_dot_after_sign);
    }
  }
  int64_t dropped = 0;
  auto read = [&]() {
    auto begin = p;
    while (p != end && fff_detail::fff_digit(*p)) {
      if (r.too_many_digits || r.mantissa >= 1000000000000000000ULL) {
        ++dropped;
        r.too_many_digits = true;
      }
      if (!store_spans || !r.too_many_digits)
        r.mantissa = r.mantissa * 10 + unsigned(*p - '0');
      ++p;
    }
    return span<const C>(begin, size_t(p - begin));
  };
  auto whole = read();
  if (Json && !whole.length)
    return fail(p, E::no_digits_in_integer_part);
  if ((Json || has(F(FFF_JS_RULE))) && whole.length > 1 && whole[0] == '0') {
    if (Json || !has(F(FFF_JS_SLOPPY_RULE)))
      return fail(whole.ptr, E::leading_zeros_in_integer_part);
    size_t i = 1;
    while (i < whole.length && whole[i] < '8')
      ++i;
    if (i == whole.length)
      return fail(whole.ptr, E::legacy_octal_integer_part);
  }
  span<const C> fraction;
  if (p != end && *p == opt.decimal_point) {
    ++p;
    fraction = read();
    if (Json && !fraction.length)
      return fail(p, E::no_digits_in_fractional_part);
  }
  if (!whole.length && !fraction.length)
    return fail(p, E::no_digits_in_mantissa);
  if (store_spans) {
    r.integer = whole;
    r.fraction = fraction;
  }
  r.exponent = (store_spans ? dropped : 0) - int64_t(fraction.length);
  const C *marker = p;
  if (p != end &&
      ((has(F::scientific) && (*p == 'e' || *p == 'E')) ||
       (has(F(64)) && (*p == 'd' || *p == 'D' || *p == '+' || *p == '-'))))
    r.exponent += fff_detail::fff_exponent(&p, end);
  if (p == marker && has(F::scientific) && !has(F::fixed)) {
    if (p != end &&
        (*p == 'e' || *p == 'E' || (has(F(64)) && (*p == 'd' || *p == 'D'))))
      ++p;
    if ((p != marker || has(F(64))) && p != end && (*p == '-' || *p == '+'))
      ++p;
    return fail(p, E::missing_exponential_part);
  }
  // Construct the result in place, including when copy elision is disabled.
  return {r.exponent, r.mantissa,        p,         E::no_error, r.negative,
          true,       r.too_many_digits, r.integer, r.fraction};
}

namespace detail {
// A binary64 rounding boundary has fewer than 770 significant decimal
// digits. Preserve a sticky digit for the rest, even for disjoint spans.
template <class C>
constexpr uint64_t long_decimal(const parsed_number_string_t<C> &s,
                                bool single) {
  char digits[771];
  size_t n = 0;
  bool sticky = false;
  const span<const C> parts[] = {s.integer, s.fraction};
  for (const auto &part : parts) {
    for (size_t i = 0; i < part.len(); ++i) {
      char c = char(part[i]);
      if (n == 0 && c == '0')
        continue;
      if (n < 770)
        digits[n++] = c;
      else
        sticky |= c != '0';
    }
  }
  if (sticky)
    digits[n++] = '1';
  return fff_detail::fff_binary<char>(digits, digits + n, nullptr, '.',
                                      s.mantissa, s.exponent, true, s.negative,
                                      single)
      .bits;
}
} // namespace detail
template <class T, class C>
  requires is_supported_float_type<T>::value
constexpr from_chars_result_t<C>
from_chars_advanced(parsed_number_string_t<C> &s, T &out) noexcept {
  constexpr bool single = sizeof(T) == 4;
  uint64_t bits = s.too_many_digits
                      ? detail::long_decimal(s, single)
                      : fff_detail::fff_binary<char>(
                            nullptr, nullptr, nullptr, '.', s.mantissa,
                            s.exponent, false, s.negative, single)
                            .bits;
  out = fff_detail::from_bits<T>(bits);
  auto magnitude = bits & (single ? 0x7fffffffu : 0x7fffffffffffffffULL);
  bool range = s.mantissa &&
               (magnitude == 0 ||
                magnitude == (single ? 0x7f800000u : 0x7ff0000000000000ULL));
  return {s.lastmatch, range ? errc::result_out_of_range : errc{}};
}
