// Agreement checks against the benchmark reference. The library and its
// independent correctness tests have no dependency on this file.
#include "fuzz_corpus.h"
#include "reference/v9/fast_float/fast_float.h"
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <utility>
namespace {
using F = fff::chars_format;
using G = fast_float::chars_format;
using H = fff::performance_hints;
using K = fast_float::performance_hints;
using namespace std;
#define SAME(name) static_assert(uint64_t(F::name) == uint64_t(G::name))
SAME(general);
SAME(fixed);
SAME(scientific);
SAME(hex);
SAME(json);
SAME(json_or_infnan);
SAME(javascript);
SAME(javascript_sloppy);
SAME(fortran);
SAME(no_infnan);
SAME(allow_leading_plus);
SAME(skip_white_space);
#undef SAME
static_assert(unsigned(H::short_numbers) == unsigned(K::short_numbers) &&
              unsigned(H::unpredictable_sign) ==
                  unsigned(K::unpredictable_sign) &&
              unsigned(H::assume_round_to_nearest) ==
                  unsigned(K::assume_round_to_nearest));
constexpr F formats[] = {F::general,
                         F::fixed,
                         F::scientific,
                         F::fortran,
                         F::general | F::no_infnan,
                         F::fixed | F::no_infnan,
                         F::scientific | F::no_infnan,
                         F::fortran | F::no_infnan,
                         F::json,
                         F::json_or_infnan,
                         F::javascript,
                         F::javascript_sloppy,
                         F::hex,
                         F::hex | F::fixed,
                         F::hex | F::scientific};
constexpr string_view samples[] = {
    "08",
    "0777",
    "00.4",
    "08.5",
    ".5",
    "5.",
    "1.8p1",
    "1.p",
    "1p-1075",
    "fff.fp1023",
    "0x1p2",
    "-0p9999",
    "F.Ap-9",
    "+1",
    " +1",
    "1",
    "1.5",
    "1,5",
    "1,",
    "1.",
    ".3",
    ",3",
    "01",
    "00.1",
    "-0",
    "0",
    "-0e3",
    "+2e-2",
    "1e+",
    "1D2",
    "1-2",
    "1.2e-3",
    "0e0",
    "12345x",
    "1.0!",
    "inf",
    "-Infinity",
    "nan",
    "NaN(foo)",
    "+inf",
    " +0.5",
    " 1",
    "+",
    "-",
    "  ",
    "",
    "1e309",
    "1e-9999",
    "1e39",
    "5e-324",
    "-2147483648",
    "18446744073709551616",
    "zz",
    "A",
    "  +FF",
    "1.8p1",
    "-0001",
    "+0000",
    "0x10",
    "  -123.5!",
    "-nan",
    "1p9999999999999999999999",
    "1.fffffffffffff8p1023",
    "1.00000000000008000000000001p0",
    "-1p-150",
    "1p-149",
    "-1.4e-45",
    "1234567890123456789123456789.12345e-20",
    "1.00000000000000011102230246251565404236316680908203125"};
constexpr size_t inputs = 1024;
size_t failed = 0;
template <class T>
string generate(mt19937_64 &rng, F fmt, char point, int base, unsigned i) {
  if (i < size(samples))
    return string(samples[i]);
  string s;
  if constexpr (is_integral_v<T>) {
    char buf[80];
    using V = conditional_t<is_same_v<T, bool>, unsigned, T>;
    auto z = to_chars(buf, buf + sizeof(buf), V(T(rng())), base);
    s.assign(buf, z.ptr);
    if (rng() % 20 == 0)
      s += "00";
    if (rng() % 6 == 0)
      s.resize(1 + rng() % s.size());
  } else if ((fmt & F::hex) != F(0)) {
    s.resize(1 + rng() % 40);
    for (auto &c : s)
      c = "0123456789abcdef"[rng() % 16];
    if (rng() % 2)
      s.insert(rng() % (1 + s.size()), 1, point);
    if (rng() % 2)
      s.insert(0, "-");
    s += rng() % 2 ? 'p' : 'P';
    s += to_string(int(rng() % 2400) - 1200);
  } else {
    bool range = rng() % 20 == 0;
    auto f = fmt & F::general;
    if (f == F::fixed)
      s = perf::number<T, F::fixed>(rng, false);
    else if (f == F::scientific)
      s = perf::number<T, F::scientific>(rng, range);
    else
      s = perf::number<T, F::general>(rng, range);
    replace(s.begin(), s.end(), '.', point);
    if ((fmt & F::fortran) == F::fortran && rng() % 2)
      replace(s.begin(), s.end(), 'e', 'D');
  }
  if ((fmt & F::allow_leading_plus) != F(0) && s.front() != '-' && rng() % 2)
    s.insert(0, "+");
  if ((fmt & F::skip_white_space) != F(0) && rng() % 2)
    s.insert(0, " ");
  if (rng() % 5 == 0 && s.size() >= 3)
    s[1 + rng() % (s.size() - 2)] = '!';
  return s;
}
template <class T, class C, unsigned h>
[[gnu::noinline]] bool match(const C *p, const C *end, F fmt, char dot,
                             int base) {
  fff::parse_options_t<C> fo(fmt, C(dot), base);
  fast_float::parse_options_t<C> go(G(fmt), C(dot), base);
  T a = T(42), b = T(42);
  fff::from_chars_result_t<C> x;
  fast_float::from_chars_result_t<C> y;
  if constexpr (h == 0) {
    x = fff::from_chars_advanced(p, end, a, fo);
    y = fast_float::from_chars_advanced(p, end, b, go);
  } else {
    x = fff::from_chars_advanced<H(h)>(p, end, a, fo);
    y = fast_float::from_chars_advanced<K(h)>(p, end, b, go);
  }
  return x.ptr == y.ptr && x.ec == y.ec && !memcmp(&a, &b, sizeof(T));
}
template <class T, class C, size_t... I>
void group(const char *type, const char *ct, F fmt, int base, char point,
           index_sequence<I...>) {
  mt19937_64 rng(740);
  size_t differences[sizeof...(I)]{};
  for (unsigned i = 0; i < inputs; i++) {
    auto s = generate<T>(rng, fmt, point, base, i);
    basic_string<C> w(s.begin(), s.end());
    auto check = [&](unsigned h, bool ok) {
      if (!ok && differences[h]++ == 0 && failed++ < 12)
        fprintf(stderr, "%s %s fmt=%u base=%d dot=%c hint=%u input=<%s>\n", ct,
                type, unsigned(fmt), base, point, h, s.c_str());
    };
    (check(I, match<T, C, I>(w.data(), w.data() + w.size(), fmt, point, base)),
     ...);
  }
  for (unsigned h = 0; h < sizeof...(I); h++)
    printf("%s,%s,%u,%d,%u,%u,%zu,%zu\n", ct, type, unsigned(fmt), base,
           unsigned(point), h, inputs, differences[h]);
}
template <class C> void probe(const char *ct) {
  for (unsigned flags = 0; flags < 4; ++flags) {
    F common = F(flags * 128);
    for (auto f : formats)
      for (char dot : {'.', ','}) {
        group<float, C>("float", ct, f | common, 10, dot,
                        make_index_sequence<8>{});
        group<double, C>("double", ct, f | common, 10, dot,
                         make_index_sequence<8>{});
      }
    for (int base = 2; base <= 36; ++base) {
#define INT(T)                                                                 \
  group<T##_t, C>(#T, ct, F::general | common, base, '.', index_sequence<0>{})
      INT(int8);
      INT(uint8);
      INT(int16);
      INT(uint16);
      INT(int32);
      INT(uint32);
      INT(int64);
      INT(uint64);
#undef INT
      group<bool, C>("bool", ct, F::general | common, base, '.',
                     index_sequence<0>{});
    }
  }
}
template <bool json>
bool check(const char *p, const char *end, F fmt, char point, bool spans) {
  auto a = fff::parse_number_string<json>(
      p, end, fff::parse_options(fmt, point), spans);
  auto b = fast_float::parse_number_string<json>(
      p, end, fast_float::parse_options(fast_float::chars_format(fmt), point),
      spans);
  if (a.mantissa != b.mantissa || a.exponent != b.exponent ||
      a.lastmatch != b.lastmatch || unsigned(a.error) != unsigned(b.error) ||
      a.negative != b.negative || a.valid != b.valid ||
      a.too_many_digits != b.too_many_digits ||
      a.integer.ptr != b.integer.ptr || a.integer.len() != b.integer.len() ||
      a.fraction.ptr != b.fraction.ptr ||
      a.fraction.len() != b.fraction.len()) {
    static int c = 0;
    if (++c < 8)
      std::printf("mismatch %u %d %.*s offset %td vs %td error %d vs %d "
                  "exponent %lld vs %lld\n",
                  unsigned(fmt), spans, int(end - p), p, a.lastmatch - p,
                  b.lastmatch - p, int(a.error), int(b.error),
                  (long long)a.exponent, (long long)b.exponent);
    return false;
  }
  return true;
}
void check_parts() {
  std::mt19937_64 rng(740);
  size_t bad = 0;
  for (unsigned i = 0; i < 200000; ++i) {
    std::string s(1 + rng() % 65, '0');
    for (char &x : s)
      x += rng() % 10;
    if (rng() % 2)
      s.insert(rng() % (s.size() + 1), 1, '.');
    if (rng() % 2)
      s.insert(0, rng() % 2 ? "+" : "-");
    if (rng() % 2)
      s += "e" + std::to_string(int(rng() % 900) - 450);
    if (rng() % 2) {
      auto k = rng() % s.size();
      s[k] = "e+-!x.oD"[rng() % 8];
    }
    if (i % 100 == 0)
      s = "1e-";
    if (i % 191 == 0)
      s = "-.";
    for (auto f : {F::general, F::fixed, F::scientific, F::fortran, F::json,
                   F::javascript, F::javascript_sloppy}) {
      char *p = s.data(), *e = p + s.size();
      for (bool store : {false, true})
        bad += !(f == F::json ? check<true>(p, e, f, '.', store)
                              : check<false>(p, e, f, '.', store));
    }
  }
  fprintf(stderr,
          "Parsed-number fields: 2800000 comparisons, %zu differences\n", bad);
  failed += bad;
}

// Exercise the scale-only API independently of tokenization.
template <class T, class Int> bool scale(Int m, int q) {
  auto a = fff::integer_times_pow10<T, H::assume_round_to_nearest>(m, q);
  auto b = fast_float::integer_times_pow10<T, K::assume_round_to_nearest>(m, q);
  return !std::memcmp(&a, &b, sizeof a);
}
void check_pow10() {
  std::mt19937_64 rng(740);
  size_t bad = 0;
  for (int i = 0; i < 100000; i++) {
    auto m = rng();
    int q = int(rng() % 710) - 370;
    bad += !scale<double>(m, q);
    bad += !scale<float>(m, q);
    bad += !scale<double>(int64_t(m), q);
    bad += !scale<float>(int64_t(m), q);
  }
  fprintf(stderr, "integer_times_pow10: 400000 comparisons, %zu differences\n",
          bad);
  failed += bad;
}

} // namespace
int main() {
  check_parts();
  check_pow10();
  puts("input,type,format,base,point_code,hints,samples,differences");
  probe<char>("char");
  probe<char8_t>("char8_t");
  probe<char16_t>("char16_t");
  probe<char32_t>("char32_t");
  probe<wchar_t>("wchar_t");
  return failed != 0;
}
