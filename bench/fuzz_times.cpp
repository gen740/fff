#include "fuzz_corpus.h"
#include "reference/v9/fast_float/fast_float.h"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fff/fff.h>
#include <numeric>
#include <vector>

namespace {
constexpr size_t width = fuzz_batch_size, batches = 8000, count = width * batches;
struct Span {
  size_t start, length;
};
struct Corpus {
  std::vector<char> bytes;
  std::vector<Span> spans;
  void add(const std::string &s) {
    // Reproduce the fuzz test's 32 rotating offsets, after the fixed cases.
    size_t offset = fuzz_offset(spans.size());
    size_t start = ((bytes.size() + 31) / 32) * 32 + offset;
    bytes.resize(start + s.size());
    std::copy(s.begin(), s.end(), bytes.begin() + start);
    spans.push_back({start, s.size()});
  }
};
template <class T>
using Bits = std::conditional_t<sizeof(T) == 8, uint64_t, uint32_t>;
template <class T, fff::chars_format F = fff::chars_format::general>
struct Trial {
#ifdef FFF_FUZZ_INTEGERS
  static constexpr int base = 10;
#else
  static constexpr int base = std::is_signed_v<T> ? 10 : 16;
#endif
  template <bool custom>
  static auto convert(const char *p, const char *end, T &v) {
    if constexpr (std::is_integral_v<T>) {
      if constexpr (custom)
        return fff::from_chars(p, end, v, base);
      else
        return fast_float::from_chars(p, end, v, base);
    } else {
      if constexpr (custom)
        return fff::from_chars(p, end, v, F);
      else
        return fast_float::from_chars(p, end, v,
                                      fast_float::chars_format(uint64_t(F)));
    }
  }
  template <bool custom>
  [[gnu::noinline]] static uint64_t parse(const char *data, const Span *span) {
    uint64_t sum = 0;
    for (size_t i = 0; i < width; ++i) {
      const char *p = data + span[i].start;
      T v = 42;
      auto r = convert<custom>(p, p + span[i].length, v);
      sum += std::bit_cast<Bits<T>>(v) + uint64_t(r.ptr - p) + unsigned(r.ec);
    }
    return sum;
  }
  static void run(const char *name) {
    Corpus c;
    c.bytes.reserve(96 * count);
    c.spans.reserve(count);
    perf::Maker make;
    if constexpr (std::is_integral_v<T>)
      make = perf::number<T, base>;
    else
      make = perf::number<T, F>;
    perf::inputs(make, count, [](size_t, const auto &) {},
                 [&](const auto &s) { c.add(s); });
    size_t invalid = 0, range = 0, partial = 0;
    for (auto [start, length] : c.spans) {
      const char *p = c.bytes.data() + start;
      T a = 42, b = 42;
      auto x = convert<false>(p, p + length, a);
      auto y = convert<true>(p, p + length, b);
      if (x.ptr != y.ptr || x.ec != y.ec ||
          std::bit_cast<Bits<T>>(a) != std::bit_cast<Bits<T>>(b)) {
        std::fprintf(stderr, "mismatch %s, offsets %td/%td ec %d/%d input ",
                     name, x.ptr - p, y.ptr - p, int(x.ec), int(y.ec));
        for (size_t i = 0; i < length; i++)
          std::fprintf(stderr, "%02x", (unsigned char)p[i]);
        std::abort();
      }
      invalid += x.ec == std::errc::invalid_argument;
      range += x.ec == std::errc::result_out_of_range;
      partial += x.ec == std::errc{} && x.ptr != p + length;
    }
    std::fprintf(stderr, "%s,%zu,%zu,%zu,%zu\n", name, count, invalid, range,
                 partial);
#ifndef FFF_FUZZ_LEGACY
    if (range > count / 10) {
      std::fprintf(stderr, "%s exceeds the 10%% range error budget\n", name);
      std::abort();
    }
#endif
    using Clock = std::chrono::steady_clock;
    std::mt19937_64 rng(741);
    std::vector<size_t> ids(batches);
    std::iota(ids.begin(), ids.end(), 0);
    struct Sample {
      size_t id;
      bool reverse;
      long long ns[2];
    };
    std::vector<Sample> samples;
    samples.reserve(9 * batches);
    for (int round = -1; round < 9; round++) {
      std::shuffle(ids.begin(), ids.end(), rng);
      for (auto id : ids) {
        Sample s{id, bool(rng() & 1), {}};
        uint64_t sum[2];
        const auto span = c.spans.data() + id * width;
        for (bool k : {s.reverse, !s.reverse}) {
          auto fn = k ? parse<true> : parse<false>;
          auto t = Clock::now();
          sum[k] = fn(c.bytes.data(), span);
          s.ns[k] = std::chrono::duration_cast<std::chrono::nanoseconds>(
                        Clock::now() - t)
                        .count();
        }
        if (sum[0] != sum[1])
          std::abort();
        if (round >= 0)
          samples.push_back(s);
      }
    }
    size_t i = 0;
    for (const auto &s : samples)
      std::printf("%s,%zu,%zu,%d,%lld,%lld\n", name, i++ / batches, s.id,
                  int(s.reverse), s.ns[0], s.ns[1]);
  }
};
} // namespace
int main() {
  std::puts("case,round,batch,fff_first,fast_float_ns,fff_ns");
  std::fprintf(stderr, "case,inputs,invalid,range,partial_success\n");
#ifdef FFF_FUZZ_INTEGERS
  Trial<int64_t>::run("int64");
  Trial<uint64_t>::run("uint64");
  Trial<int32_t>::run("int32");
  Trial<uint32_t>::run("uint32");
#else
  Trial<double>::run("double");
  Trial<float>::run("float");
  Trial<int64_t>::run("int64");
  Trial<uint64_t>::run("uint64_hex");
  using F = fff::chars_format;
  Trial<double, F::json>::run("json");
  Trial<double, F::fixed>::run("fixed");
  Trial<double, F::scientific>::run("scientific");
  Trial<double, F::fortran>::run("fortran");
#endif
}
