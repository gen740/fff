#pragma once
// Archived seed-740 benchmark replay only. Included by fuzz_inputs.h.
template <class Before, class Test>
void fuzz_inputs(std::size_t count, Before before, Test test,
                 std::uint64_t seed = fuzz_default_seed) {
  std::mt19937_64 rng(seed);
  for (std::size_t i = 0; i < count; i++) {
    std::string s = rng() % 2 ? "-" : "";
    std::size_t digits = rng() % 2 ? rng() % 16 : rng() % 64;
    for (std::size_t j = 0; j < digits; j++)
      s += char('0' + rng() % 10);
    if (rng() % 2)
      s.insert(rng() % (s.size() + 1), ".");
    if (rng() % 5 == 0) {
      // Specify draw order even when compilers evaluate + differently.
      const char *marker = rng() % 2 ? "e+" : "E-";
      s += marker + std::to_string(rng() % 400);
    }
    // Only the archived timing corpus mixed stress inputs into the sample.
    if (i % 1000 == 0)
      s += "." + std::string(2048, '9');
    before(i, s);
    // Reproduce the archived seed-740 timing corpus.
    if (rng() % 2)
      s += ",12345678901234567890";
    if (!s.empty() && rng() % 3 == 0) {
      const char byte = char(rng());
      s[rng() % s.size()] = byte;
    }
    if (rng() % 4 == 0)
      s.resize(rng() % (s.size() + 1));
    test(s);
  }
}
