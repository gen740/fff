#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <random>
#include <string>

inline constexpr std::size_t fuzz_batch_size = 125;
inline constexpr std::uint64_t fuzz_default_seed = 740;

// The native test runs 160 rounding and 1100 decimal-point cases first.
constexpr std::size_t fuzz_offset(std::size_t i) {
  return (160 + 1100 + i) % 32 + 1;
}

#ifdef FFF_FUZZ_LEGACY
#include "fuzz_inputs_legacy.h"
#else
// Pick the final byte length first. At most one interior digit changes.
template <class Before, class Test>
void fuzz_inputs(std::size_t count, Before before, Test test,
                 std::uint64_t seed = fuzz_default_seed) {
  std::mt19937_64 rng(seed);
  for (std::size_t i = 0; i < count; ++i) {
    std::string s(rng() % 65, '0');
    const bool neg = s.size() > 1 && rng() % 2;
    if (neg)
      s[0] = '-';
    for (std::size_t j = neg; j < s.size(); ++j)
      s[j] = char('0' + rng() % 10);
    before(i, s);

    const auto digits = s.size() - neg;
    const auto kind = rng() % 8;
    if (digits >= 3 && kind < 4) {
      auto span = digits - 2;
      if (kind == 1)
        span = std::min<std::size_t>(span, 3); // 1–3 exponent digits
      char &c = s[s.size() - 2 - rng() % span];
      if (kind < 2)
        c = kind == 0 ? '.' : 'e';
      else {
        const auto b = rng() % 246; // Skip the ten ASCII digit codes.
        c = char(b < '0' ? b : b + 10);
      }
    }
    test(s);
  }
}
#endif
