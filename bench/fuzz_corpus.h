#pragma once
#include "../tests/fuzz_inputs.h"
#include <fff/fff.h>
#include <limits>
#include <type_traits>

// Shared by the timing driver and ./fuzz --type. Keep the independent,
// wider correctness corpus in tests/fuzz_inputs.h.
namespace perf {
using Maker = std::string (*)(std::mt19937_64 &, bool);
using Format = fff::chars_format;
using Hint = fff::performance_hints;

template <class T, auto option>
std::string number(std::mt19937_64 &rng, bool range) {
  using Limits = std::numeric_limits<T>;
  constexpr bool integer = std::is_integral_v<T>;
  constexpr bool hex = integer && int(option) == 16;
  constexpr int radix = hex ? 16 : 10;
  constexpr int max_digits =
      integer ? (hex ? 16 : Limits::digits10 + 1) : Limits::max_digits10;
  // Choose the length first, keeping short numbers as likely as long ones.
  const int n = integer && range ? max_digits + 1 : 1 + rng() % max_digits;
  std::string s(n, '0');
  do {
    for (char &c : s)
      c = "0123456789abcdef"[rng() % radix];
    if ((n > 1 || range) && s[0] == '0')
      continue;
    if constexpr (integer && !hex) {
      // Resample only the digits, never the length.
      if (n == max_digits && s > std::to_string(Limits::max()))
        continue;
    }
    break;
  } while (true);

  if constexpr (!integer) {
    const int point = 1 + rng() % n;
    if (point < n)
      s.insert(point, 1, '.');
    if constexpr (option != Format::fixed) {
      if (range || option == Format::scientific || rng() % 4 == 0) {
        // Bound the normalized exponent, including digits before the point.
        constexpr int lo = sizeof(T) == 4 ? -44 : -323;
        constexpr int hi = Limits::max_exponent10;
        int exponent = lo + int(rng() % (hi - lo)) - (point - 1);
        if (range)
          exponent = rng() % 2 ? hi + 1 : lo - max_digits - 2;
        s += exponent < 0 ? "e" : "e+";
        s += std::to_string(exponent);
      }
    }
  }
  if (Limits::is_signed && rng() % 2)
    s.insert(0, 1, '-');
  return s;
}

// A random sign is independent of the length of the magnitude. Leave room
// for it when choosing a width. Include a few deliberate misses to exercise
// fallback, with an upper bound on every prefix including small CLI previews.
template <class Before, class Test>
void short_inputs(std::size_t count, Before before, Test test,
                  std::uint64_t seed) {
  std::mt19937_64 rng(seed);
  std::size_t misses = 0;
  for (std::size_t i = 0; i < count; ++i) {
    const bool miss = rng() % 20 == 0 && misses < (i + 1) / 10;
    misses += miss;
    const bool neg = rng() % 2;
    const bool broken = miss && rng() % 2;
    const auto n = broken ? 3 + rng() % 5
                   : miss ? 9 + rng() % 9
                          : 1 + rng() % (8 - neg);
    std::string s(n, '0');
    for (char &c : s)
      c = '0' + rng() % 10;
    if (!broken && n >= 3 && rng() % 4)
      s[1 + rng() % (n - 2)] = '.';
    if (neg)
      s.insert(0, 1, '-');
    before(i, s);
    if (broken) {
      const auto pos = neg + 1 + rng() % (n - 2);
      s[pos] = "!x, "[rng() % 4];
    }
    test(s);
  }
}

template <class Before, class Test>
void inputs(Maker make, std::size_t count, Before before, Test test,
            std::uint64_t seed = fuzz_default_seed, Hint hint = Hint::none) {
  if ((hint & Hint::short_numbers) != Hint::none)
    return short_inputs(count, before, test, seed);
#ifdef FFF_FUZZ_LEGACY
  make = nullptr;
#endif
  if (!make)
    return fuzz_inputs(count, before, test, seed);

  std::mt19937_64 rng(seed);
  std::size_t ranges = 0;
  for (std::size_t i = 0; i < count; ++i) {
    // Target 5%, never exceeding 10% of any prefix of the stream.
    bool range = rng() % 20 == 0 && ranges < (i + 1) / 10;
    ranges += range;
    auto s = make(rng, range);
    before(i, s);
    if (!range && s.size() >= 3 && rng() % 5 == 0) {
      // A single stop byte. Avoid creating an exponent by accident.
      constexpr char stops[] = " ,;:_/|!@#%)]}xZ\t\r\n\0\x80\xff";
      const auto pos = 1 + rng() % (s.size() - 2);
      if (s[pos] >= '0' && s[pos] <= '9' && s[pos - 1] != '-')
        s[pos] = stops[rng() % (sizeof(stops) - 1)];
    }
    test(s);
  }
}
} // namespace perf
