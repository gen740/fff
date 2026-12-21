#include "fuzz_corpus.h"
#include "reference/v9/fast_float/fast_float.h"
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace std;
constexpr int width = 4096, batches = 16, rounds = 15;
struct Span {
  uint32_t offset, length;
};
struct Corpus {
  vector<char> data;
  vector<Span> spans;
  void add(const string &s) {
    spans.push_back({uint32_t(data.size()), uint32_t(s.size())});
    data.insert(data.end(), s.begin(), s.end());
    data.push_back(',');
  }
};
template <class T> Corpus make(string_view name) {
  Corpus c;
  constexpr int count = width * batches;
  if (name == "mixed") {
    perf::inputs(
        perf::number<T, fff::chars_format::general>, count,
        [](size_t, const auto &) {}, [&](const auto &s) { c.add(s); });
    return c;
  }
  mt19937_64 rng(740);
  for (int i = 0; i < count; i++) {
    int n = 1 + rng() % 8;
    if (name == "4-8")
      n = 4 + rng() % 5;
    if (name == "1-3")
      n = 1 + rng() % 3;
    if (name == "digits8")
      n = 8;
    if (name == "partial")
      n = 1 + rng() % 7;
    if (name == "fixed")
      n = 6;
    if (name == "exp")
      n = 3 + rng() % 4;
    string s(n, '0');
    for (auto &ch : s)
      ch = '0' + rng() % 10;
    if (name == "fixed")
      s[3] = '.';
    else if (name != "digits8") {
      int start = n > 1 && rng() % 2;
      if (start)
        s[0] = '-';
      if (n - start >= 3 && rng() % 4)
        s[start + 1 + rng() % (n - start - 2)] = '.';
    }
    if (name == "exp") {
      s += 'e';
      s += '0' + rng() % 10;
    }
    if (name == "partial")
      s += '!';
    if (name == "repeat")
      s = array{"0", "1.0", "0.75", "-2"}[i % 4];
    c.add(s);
  }
  // Replay the 1-8 corpus with the remainder of the stream visible.
  if (name == "stream")
    for (auto &span : c.spans)
      span.length = c.data.size() - span.offset;
  return c;
}
template <class T>
using Bits = conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
template <int I, class T>
[[gnu::always_inline]] inline auto convert(const char *p, const char *end,
                                           T &v) {
  if constexpr (I == 0)
    return fast_float::from_chars(p, end, v);
  else if constexpr (I == 1)
    return fast_float::from_chars<fast_float::performance_hints::short_numbers>(
        p, end, v);
  else if constexpr (I == 2)
    return fff::from_chars(p, end, v);
  else
    return fff::from_chars<fff::performance_hints::short_numbers>(p, end, v);
}
// Keep the same batch boundary and checksum for all four inline APIs.
template <int I, class T>
[[gnu::noinline]] uint64_t parse(const char *data, const Span *span) {
  uint64_t sum = 0;
  for (int i = 0; i < width; i++) {
    auto p = data + span[i].offset;
    T v = 42;
    auto r = convert<I>(p, p + span[i].length, v);
    sum += bit_cast<Bits<T>>(v) + uint64_t(r.ptr - p) + unsigned(r.ec);
  }
  return sum;
}
template <int I, class T> void check(const Corpus &c) {
  for (auto [o, n] : c.spans) {
    auto p = c.data.data() + o;
    T a = 42, b = 42;
    auto x = convert<2>(p, p + n, a);
    auto y = convert<I>(p, p + n, b);
    if (x.ec != y.ec || x.ptr != y.ptr ||
        bit_cast<Bits<T>>(a) != bit_cast<Bits<T>>(b)) {
      fprintf(stderr, "mismatch %d %.*s %td/%td %a/%a\n", I, int(min(24u, n)),
              p, x.ptr - p, y.ptr - p, double(a), double(b));
      abort();
    }
  }
}
template <class T> void run(const char *type) {
  using Clock = chrono::steady_clock;
  mt19937_64 rng(741);
  constexpr array fn = {parse<0, T>, parse<1, T>, parse<2, T>, parse<3, T>};
  for (const char *name : {"1-8", "4-8", "1-3", "digits8", "fixed", "repeat",
                           "exp", "partial", "mixed", "stream"}) {
    auto c = make<T>(name);
    check<0, T>(c);
    check<1, T>(c);
    check<3, T>(c);
    array<int, fn.size()> order;
    array<int, batches> ids;
    iota(order.begin(), order.end(), 0);
    iota(ids.begin(), ids.end(), 0);
    for (int r = -1; r < rounds; r++) {
      shuffle(ids.begin(), ids.end(), rng);
      for (auto b : ids) {
        shuffle(order.begin(), order.end(), rng);
        array<long long, fn.size()> times;
        array<uint64_t, fn.size()> sums;
        for (auto i : order) {
          auto t = Clock::now();
          sums[i] = fn[i](c.data.data(), c.spans.data() + b * width);
          times[i] =
              chrono::duration_cast<chrono::nanoseconds>(Clock::now() - t)
                  .count();
        }
        for (auto s : sums)
          if (s != sums[0])
            abort();
        if (r >= 0) {
          printf("%s,%s,%d,%d", type, name, r, b);
          for (auto ns : times)
            printf(",%.6f", double(ns) / width);
          puts("");
        }
      }
    }
  }
}
} // namespace
int main() {
  puts("type,case,round,batch,fast_float_ns,fast_float_short_ns,fff_ns,fff_"
       "short_ns");
  run<double>("double");
  run<float>("float");
}
