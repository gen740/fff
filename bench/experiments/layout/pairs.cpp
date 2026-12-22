#include "bench/fuzz_corpus.h"
#include "caller.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <random>
#include <string>
#include <vector>
using namespace std;

namespace before {
Reader fp32, fp64, i64, u64;
}
namespace after {
Reader fp32, fp64, i64, u64;
}
template <class T>
void compare(const char *type, const char *profile, Reader *baseline,
             Reader *candidate, unsigned seed, int batches, int passes) {
  vector<char> data;
  vector<Span> spans;
  unsigned len = atoi(profile);
  unsigned count = len >= 4096 ? 32 : len >= 512 ? 128 : len >= 64 ? 256 : 1000;
  // Rotate through 16 long batches. Keep distinct short and mixed batches.
  int corpus = len >= 64 ? min(16, batches) : batches;
  data.reserve((len + 96) * count * corpus);
  auto add = [&](const string &s) {
    size_t p = ((data.size() + 31) & ~size_t(31)) + fuzz_offset(spans.size());
    spans.push_back({p, s.size()});
    data.resize(p + s.size());
    copy(s.begin(), s.end(), data.begin() + p);
  };
  mt19937_64 gen(seed);
  if (*profile == 'm' || *profile == 's') {
    perf::Maker maker;
    if constexpr (is_integral_v<T>)
      maker = perf::number<T, 10>;
    else
      maker = perf::number<T, perf::Format::general>;
    perf::inputs(
        maker, count * corpus, [](size_t, const string &) {}, add, seed,
        *profile == 's' ? perf::Hint::short_numbers : perf::Hint::none);
  } else {
    // The 16-digit profile spans 16--19 integer digits. Long decimal
    // bodies alternate between complete, early-stop and exponent cases.
    for (size_t i = 0; i < count * corpus; i++) {
      unsigned n = len >= 64   ? len + gen() % 64
                   : len == 16 ? 16 + gen() % 4
                               : len;
      string s(n, '0');
      for (auto &v : s)
        v = '0' + gen() % 10;
      if (len >= 64) {
        s[0] = '1';
        s[1] = '.';
        if (i % 3 == 1)
          s[21 + gen() % (n - 21)] = '@';
        else if (i % 3 == 2)
          s += "e-3";
      }
      if (len == 17)
        s.insert(1, ".");
      add(s);
    }
  }
  vector<uint64_t> expected(corpus);
  vector<unsigned> bytes(corpus);
  for (int b = 0; b < corpus; b++) {
    auto xs = spans.data() + b * count;
    expected[b] = baseline(data.data(), xs, count);
    if (expected[b] != candidate(data.data(), xs, count))
      abort();
    for (unsigned i = 0; i < count; ++i)
      bytes[b] += xs[i].length;
  }
  mt19937_64 rng(seed + 987);
  vector<int> ids(batches), order(batches);
  iota(ids.begin(), ids.end(), 0);
  Reader *fn[] = {baseline, candidate};
  // Discard the warmup. Reverse the first reader for each batch on
  // the next pass and reshuffle the order of the batches.
  for (int r = -1; r < passes; r++) {
    shuffle(ids.begin(), ids.end(), rng);
    if (r % 2 == 0 || r < 0) {
      for (auto &x : order)
        x = rng() & 1;
    }
    for (int b : ids) {
      auto xs = spans.data() + (b % corpus) * count;
      int first = order[b] ^ (r & 1);
      long long times[2];
      for (int i = 0; i < 2; i++) {
        int v = first ^ i;
        auto f = fn[v];
        auto t = chrono::steady_clock::now();
        auto sum = f(data.data(), xs, count);
        auto e = chrono::steady_clock::now();
        if (sum != expected[b % corpus])
          abort();
        times[v] = chrono::duration_cast<chrono::nanoseconds>(e - t).count();
      }
      if (r >= 0)
        printf("%u,%s,%s,%d,%d,%u,%u,%d,%lld,%lld\n", seed, type, profile, r, b,
               count, bytes[b % corpus], first, times[0], times[1]);
    }
  }
}
int main(int argc, char **argv) {
  if (argc != 4)
    return 2;
  const unsigned seed = unsigned(atoi(argv[1]));
  const int batches = atoi(argv[2]), passes = atoi(argv[3]);
  if (batches <= 0 || passes <= 0 || passes % 2)
    return 2;
  puts("seed,type,profile,round,batch,count,bytes,first,before,after");
  for (auto p : {"mixed", "short", "17", "96", "512", "4096"}) {
    compare<float>("float", p, before::fp32, after::fp32, seed, batches,
                   passes);
    compare<double>("double", p, before::fp64, after::fp64, seed, batches,
                    passes);
  }
  for (auto p : {"mixed", "7", "16"})
    compare<int64_t>("int64", p, before::i64, after::i64, seed, batches,
                     passes);
  compare<uint64_t>("uint64", "mixed", before::u64, after::u64, seed, batches,
                    passes);
}
