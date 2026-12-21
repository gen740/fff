// Compare separately compiled integer kernels on shuffled, matched batches.
#include <bit>
#include <cstdint>
#include <fff/fff.h>
#include <type_traits>

struct Span {
  uint32_t offset, size;
};
using Kernel = uint64_t (*)(const char *, const Span *);
constexpr int width = 1000;
#ifdef FFF_VARIANT
template <class T>
[[gnu::noinline]] static uint64_t parse_int(const char *p, const Span *s) {
  uint64_t sum = 0;
  for (int i = 0; i < width; i++) {
    auto b = p + s[i].offset;
    T value = 42;
    auto r = fff::from_chars(b, b + s[i].size, value);
    sum += std::bit_cast<std::make_unsigned_t<T>>(value) + uint64_t(r.ptr - b) +
           unsigned(r.ec);
  }
  return sum;
}
extern "C" Kernel FFF_VARIANT(int type) {
  constexpr Kernel f[] = {parse_int<int64_t>, parse_int<uint64_t>,
                          parse_int<int32_t>, parse_int<uint32_t>};
  return f[type];
}
#else
#include "fuzz_corpus.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <random>
#include <string>
#include <vector>
extern "C" {
Kernel general(int), swar(int), avx2(int), assembly(int), selected(int);
Kernel avx2_32(int), asm_32(int), load_32(int);
}
using Get = Kernel (*)(int);
#if FFF_INT64_STUDY
constexpr Get get[] = {avx2, assembly, avx2_32, asm_32, load_32,
                       selected};
constexpr const char *labels[] = {"avx2_16", "asm_16", "avx2_32", "asm_32",
                                  "load_32", "selected"};
#else
constexpr const char *labels[] = {"general", "swar", "avx2", "assembly",
                                  "selected"};
constexpr Get get[] = {general, swar, avx2, assembly, selected};
#endif
static_assert(std::size(get) == std::size(labels));
constexpr int rounds = 9, batches = 1000;
using Clock = std::chrono::steady_clock;
void time_set(int type, const char *name, const char *group,
              const std::vector<char> &bytes, const std::vector<Span> &spans) {
  std::mt19937_64 rng(741);
  constexpr size_t n = std::size(labels);
  std::array<Kernel, n> kernels;
  for (size_t j = 0; j < n; j++)
    kernels[j] = get[j](type);
  std::array<int, n> order;
  std::iota(order.begin(), order.end(), 0);
  std::vector<int> blocks(spans.size() / width);
  std::iota(blocks.begin(), blocks.end(), 0);
  for (int r = -1; r < rounds; r++) {
    std::shuffle(blocks.begin(), blocks.end(), rng);
    for (int b : blocks) {
      std::shuffle(order.begin(), order.end(), rng);
      std::array<uint64_t, n> sums;
      std::array<long long, n> times;
      for (int k : order) {
        auto f = kernels[k];
        auto p = bytes.data();
        auto s = spans.data() + b * width;
        auto t0 = Clock::now();
        sums[k] = f(p, s);
        auto t1 = Clock::now();
        times[k] = std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0)
                       .count();
      }
      for (size_t k = 0; k < n; k++)
        if (sums[k] != sums[0] || times[k] <= 0) {
          std::fprintf(stderr, "mismatch %s %s %s %d\n", labels[k], name, group,
                       b);
          std::abort();
        }
      if (r >= 0) {
        std::printf("%s,%s,%d,%d", name, group, r, b);
        for (auto t : times)
          std::printf(",%lld", t);
        std::puts("");
      }
    }
  }
}
template <class T> void run(int type, const char *name) {
  std::vector<char> bytes;
  std::vector<Span> spans;
  std::array<std::vector<Span>, 22> by_length;
  std::vector<Span> partial, whole, range;
  perf::inputs(
      perf::number<T, 10>, width * batches, [](size_t, const auto &) {},
      [&](const std::string &s) {
        Span span{uint32_t(bytes.size()), uint32_t(s.size())};
        spans.push_back(span);
        T x = 0;
        auto r = fff::from_chars(s.data(), s.data() + s.size(), x);
        if (r.ec == std::errc::result_out_of_range)
          range.push_back(span);
        else if (!r)
          std::abort();
        else if (r.ptr != s.data() + s.size())
          partial.push_back(span);
        else {
          whole.push_back(span);
          by_length.at(s.size() - (s[0] == '-')).push_back(span);
        }
        bytes.insert(bytes.end(), s.begin(), s.end());
      });
  time_set(type, name, "all", bytes, spans);
  // The grouped samples omit the last incomplete batch.
  for (unsigned n = 1; n < by_length.size(); n++) {
    auto &v = by_length[n];
    if (v.size() > 12000)
      v.resize(12000);
    time_set(type, name, std::to_string(n).c_str(), bytes, v);
  }
  for (auto v : {&whole, &partial, &range}) {
    if (v->size() > 100000)
      v->resize(100000);
    time_set(type, name,
             v == &whole   ? "whole"
             : v == &range ? "range"
                           : "partial",
             bytes, *v);
  }
}
int main() {
  std::printf("type,group,round,batch");
  for (auto label : labels)
    std::printf(",%s", label);
  std::puts("");
  run<int64_t>(0, "int64");
  run<uint64_t>(1, "uint64");
#if !FFF_INT64_STUDY
  run<int32_t>(2, "int32");
  run<uint32_t>(3, "uint32");
#endif
}
#endif
