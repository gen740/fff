#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fff/fff.h>
#include <mpfr.h>
#include <random>
#include <string>
int main(int argc, char **argv) {
  std::mt19937_64 rng(740);
  mpfr_t lo, hi;
  mpfr_inits2(4096, lo, hi, (mpfr_ptr)0);
  size_t n = 0;
  auto test = [&](const std::string &s, bool hex = false) {
    auto fmt = hex ? fff::chars_format::hex : fff::chars_format::general;
    if (mpfr_set_str(lo, s.c_str(), hex ? 16 : 10, MPFR_RNDD) ||
        mpfr_set_str(hi, s.c_str(), hex ? 16 : 10, MPFR_RNDU))
      std::abort();
    auto run = [&](auto get) {
      auto a = get(lo, MPFR_RNDN), b = get(hi, MPFR_RNDN);
      using T = decltype(a);
      T x = 42;
      auto r = fff::from_chars(s.data(), s.data() + s.size(), x, fmt);
      T hinted = 42;
      auto h = fff::from_chars<fff::performance_hints::short_numbers |
                               fff::performance_hints::assume_round_to_nearest |
                               fff::performance_hints::unpredictable_sign>(
          s.data(), s.data() + s.size(), hinted, fmt);
      if (!hex) {
        auto parts = fff::parse_number_string<false>(
            s.data(), s.data() + s.size(), fff::parse_options{});
        T y = 42;
        auto t = fff::from_chars_advanced(parts, y);
        if (!parts.valid || t.ptr != r.ptr || t.ec != r.ec ||
            std::memcmp(&a, &y, sizeof a)) {
          std::fprintf(stderr, "two-stage conversion mismatch %s\n", s.c_str());
          std::abort();
        }
      }
      bool range = std::isinf(a) || (a == 0 && !mpfr_zero_p(lo));
      if (std::memcmp(&a, &b, sizeof a) || std::memcmp(&x, &a, sizeof a) ||
          std::memcmp(&hinted, &a, sizeof a) || h.ptr != r.ptr ||
          h.ec != r.ec || r.ptr != s.data() + s.size() ||
          r.ec != (range ? std::errc::result_out_of_range : std::errc{})) {
        std::fprintf(stderr, "MPFR seed 740: %s (%a vs %a)\n", s.c_str(),
                     double(x), double(a));
        std::abort();
      }
    };
    run(mpfr_get_d);
    run(mpfr_get_flt);
    n++;
  };
  std::string line;
  if (argc > 2) {
    FILE *f = std::fopen(argv[2], "r");
    if (!f)
      return 1;
    char buf[8192];
    while (std::fgets(buf, sizeof buf, f)) {
      line = buf;
      line.pop_back();
      test(line);
    }
    std::fclose(f);
  }
  for (int i = 0; i < (argc > 1 ? std::atoi(argv[1]) : 200000); i++) {
    int digits =
        i % 100 == 0 ? 1000 : (i % 2 ? 16 + rng() % 4 : 1 + rng() % 40);
    std::string s;
    for (int j = 0; j < digits; j++)
      s += char('0' + rng() % 10);
    int point = rng() % (digits + 1);
    s.insert(point, ".");
    if (rng() % 2)
      s = "-" + s;
    if (i % 3)
      s += "e" + std::to_string(int(rng() % 680) - 345 - point);
    test(s);
  }
  for (int i = 0; i < 65536; ++i) {
    size_t len = 1 + rng() % 8;
    std::string s(len, '0');
    for (char &digit : s)
      digit += rng() % 10;
    size_t sign = len > 1 && rng() % 2;
    if (sign)
      s.front() = '-';
    if (len - sign > 1 && rng() % 2)
      s[sign + rng() % (len - sign)] = '.';
    test(s);
  }
  for (auto s : {"1p-1075", "1p-1074", "-1p-150", "1.fffffep127",
                 "1.fffffffffffff8p1023", "1.0000000000000800000000001p0"})
    test(s, true);
  for (int i = 0; i < 50000; ++i) {
    std::string s(1 + rng() % 65, '0');
    for (auto &c : s)
      c = "0123456789abcdef"[rng() % 16];
    s.insert(rng() % (s.size() + 1), 1, '.');
    if (rng() % 2)
      s.insert(0, "-");
    s += 'p';
    s += std::to_string(int(rng() % 2600) - 1450);
    test(s, true);
    uint64_t m = rng();
    int exp = int(rng() % 700) - 360;
    auto dec = std::to_string(m) + "e" + std::to_string(exp);
    if (mpfr_set_str(lo, dec.c_str(), 10, MPFR_RNDN))
      std::abort();
    if (fff::integer_times_pow10(m, exp) != mpfr_get_d(lo, MPFR_RNDN) ||
        fff::integer_times_pow10<
            float, fff::performance_hints::assume_round_to_nearest>(m, exp) !=
            mpfr_get_flt(lo, MPFR_RNDN))
      std::abort();
  }
  std::printf("MPFR %s: %zu decimal and hex strings plus 50000 scaled "
              "integers, both precisions passed\n",
              mpfr_get_version(), n);
  mpfr_clears(lo, hi, (mpfr_ptr)0);
}
