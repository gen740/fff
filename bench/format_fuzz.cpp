// Replay the parsing benchmark's original batches. Only the output
// loops are timed. A rejected input never supplies a placeholder value.
#include "fuzz_corpus.h"
#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <numeric>
#include <vector>
#include <zmij-to-chars.h>
#ifdef FFF_ZMIJ_SINGLE_TU
#include <zmij.cc>
#endif

namespace {
constexpr size_t width = 1000, batches = 1000, rounds = 9;
enum Writer { baseline, normal, overwrite };
#ifdef FFF_BENCH_OVERWRITE
constexpr unsigned writers = 3;
#else
constexpr unsigned writers = 2;
#endif
struct Slot {
  char bytes[48];
};
static_assert(sizeof(Slot) >= zmij::double_buffer_size);

struct Batch {
  unsigned partial{}, invalid{}, range{}, different{};
  unsigned bytes[2]{};
  size_t size() const { return width - invalid - range; }
};

template <class T> auto reference(char *p, char *end, T v) {
  if constexpr (std::is_integral_v<T>)
    return std::to_chars(p, end, v);
  else
    return zmij::to_chars(p, end, v);
}

template <class T, Writer writer>
[[gnu::noinline]] unsigned write_batch(const T *values, size_t count,
                                       Slot *out) {
  unsigned total = 0;
  for (size_t i = 0; i < count; ++i) {
    auto p = out[i].bytes;
    auto r = [&]() {
      if constexpr (writer == overwrite)
        return fff::to_chars_overwrite(p, p + sizeof(Slot), values[i]);
      else if constexpr (writer == normal)
        return fff::to_chars(p, p + sizeof(Slot), values[i]);
      else
        return reference(p, p + sizeof(Slot), values[i]);
    }();
    total += unsigned(r.ptr - p) + unsigned(r.ec);
  }
  asm volatile("" : : "r"(out) : "memory");
  return total;
}

template <class T> auto bits(T value) {
  using U = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
  return std::bit_cast<U>(value);
}

// Validate the rounded value and consumed prefix independently. Compare
// published bytes and check the fff suffix. Different exponent notation is
// allowed for Żmij provided it round-trips to exactly the same bits.
template <class T>
void measure(const char *type, uint64_t seed, bool small = false) {
  constexpr auto make = []() -> perf::Maker {
    if constexpr (std::is_integral_v<T>)
      return perf::number<T, 10>;
    else
      return perf::number<T, perf::Format::general>;
  }();
  const char *profile = small                   ? "short"
                        : std::is_integral_v<T> ? "decimal"
                                                : "mixed";
  std::vector<Batch> groups(batches);
  std::vector<T> values;
  values.reserve(batches * width);
  auto fail = [&](const char *why, size_t index) {
    std::fprintf(stderr,
                 "%s at ./fuzz --type %s %s--seed %llu --skip %zu --count 1 "
                 "--to-chars\n",
                 why, type, small ? "--hint short_numbers " : "",
                 (unsigned long long)seed, index);
    std::abort();
  };
  size_t index = 0, changed = 0;
  perf::inputs(
      make, batches * width, [](size_t, const auto &) {},
      [&](const std::string &s) {
        const size_t i = index++;
        auto &b = groups[i / width];
        auto p = s.data(), end = p + s.size();
        T v{}, check{};
        auto r = fff::from_chars(p, end, v);
        auto oracle = std::from_chars(p, end, check);
        if (r.ec != oracle.ec || r.ptr != oracle.ptr ||
            (r && bits(v) != bits(check)))
          fail("parse mismatch", i);
        if (r.ec == std::errc::result_out_of_range) {
          ++b.range;
          return;
        }
        if (r.ec == std::errc::invalid_argument) {
          ++b.invalid;
          return;
        }
        if (!r)
          fail("unexpected parse error", i);
        b.partial += r.ptr != end;
        values.push_back(v);

        char a[48], f[48], z[48];
        std::memset(a, '!', sizeof a);
        std::memset(f, '!', sizeof f);
        auto x = reference(a, a + sizeof a, v);
        auto y = fff::to_chars(f, f + sizeof f, v);
        auto std_result = std::to_chars(z, z + sizeof z, v);
        auto matches = [&](const char *first, const char *last) {
          T back{};
          auto k = std::from_chars(first, last, back);
          return k.ec == std::errc{} && k.ptr == last && bits(back) == bits(v);
        };
        if (x.ec != std::errc{} || !y || std_result.ec != std::errc{} ||
            y.ptr - f != std_result.ptr - z || std::memcmp(f, z, y.ptr - f) ||
            !matches(a, x.ptr) || !matches(f, y.ptr)) {
          std::fprintf(stderr,
                       "reference [%.*s] fff [%.*s] std [%.*s] ec %d/%d/%d, "
                       "roundtrip %d/%d\n",
                       int(x.ptr - a), a, int(y.ptr - f), f,
                       int(std_result.ptr - z), z, int(x.ec), int(y.ec),
                       int(std_result.ec), matches(a, x.ptr),
                       matches(f, y.ptr));
          fail("format mismatch", i);
        }
        for (char *q = y.ptr; q != f + sizeof f; ++q)
          if (*q != '!')
            fail("fff modified the output suffix", i);
        if constexpr (writers == 3) {
          char w[sizeof(Slot) + 1];
          w[sizeof(Slot)] = '!';
          auto o = fff::to_chars_overwrite(w, w + sizeof(Slot), v);
          if (!o || o.ptr - w != y.ptr - f || std::memcmp(w, f, y.ptr - f) ||
              w[sizeof(Slot)] != '!')
            fail("overwrite mismatch", i);
        }
        changed +=
            std::any_of(x.ptr, a + sizeof a, [](char c) { return c != '!'; });
        b.different += x.ptr - a != y.ptr - f || std::memcmp(a, f, y.ptr - f);
        b.bytes[0] += unsigned(x.ptr - a);
        b.bytes[1] += unsigned(y.ptr - f);
      },
      seed, small ? perf::Hint::short_numbers : perf::Hint::none);

  std::array<size_t, batches> offsets, ids;
  size_t next = 0;
  for (size_t b = 0; b < batches; b++) {
    if (!groups[b].size())
      fail("empty batch", b * width);
    offsets[b] = next;
    next += groups[b].size();
  }
  if (next != values.size() || next < index * 9 / 10)
    fail("bad counts", 0);
  std::fprintf(stderr,
               "%s %s: suffix changed in %zu/%zu reference, 0/%zu fff\n", type,
               profile, changed, next, next);
  std::iota(ids.begin(), ids.end(), 0);
  std::mt19937_64 order(seed + 1);
  // Insert the third writer independently to keep the same shuffled
  // batches and relative order of the original two writers.
  std::mt19937_64 insertion(seed + 2);
  std::vector<Slot> storage(writers * width);
  using Clock = std::chrono::steady_clock;
  for (int pass = -1; pass < int(rounds); ++pass) {
    std::shuffle(ids.begin(), ids.end(), order);
    for (auto id : ids) {
      const auto &b = groups[id];
      const T *input = values.data() + offsets[id];
      size_t n = b.size();
      long long ns[3]{};
      unsigned first = order() & 1;
      std::array<unsigned, 3> sequence{first, first ^ 1u, overwrite};
      unsigned pos = 2;
      if constexpr (writers == 3) {
        pos = insertion() % 3;
        std::rotate(sequence.begin() + pos, sequence.begin() + 2,
                    sequence.end());
      }
      for (unsigned j = 0; j < writers; ++j) {
        unsigned k = sequence[j];
        auto fn =
            k == normal ? write_batch<T, normal> : write_batch<T, baseline>;
        if constexpr (writers == 3)
          if (k == overwrite)
            fn = write_batch<T, overwrite>;
        Slot *out = storage.data() + k * width;
        auto start = Clock::now();
        auto length = fn(input, n, out);
        auto stop = Clock::now();
        ns[k] =
            std::chrono::duration_cast<std::chrono::nanoseconds>(stop - start)
                .count();
        if (length != b.bytes[k != baseline] || ns[k] <= 0)
          fail("invalid measurement", id * width);
      }
      if (pass >= 0) {
        std::printf("%llu,%s,%s,%d,%zu,%zu,%u,%u,%u,%u,%u,%u,%u,%lld,%lld",
                    (unsigned long long)seed, type, profile, pass, id, n,
                    b.partial, b.invalid, b.range, b.different, b.bytes[0],
                    b.bytes[1], first, ns[0], ns[1]);
        if constexpr (writers == 3)
          std::printf(",%u,%lld", pos, ns[overwrite]);
        std::putchar('\n');
      }
    }
  }
}
} // namespace
int main(int argc, char **argv) {
  uint64_t seed = fuzz_default_seed;
  if (argc > 2)
    return 2;
  if (argc == 2) {
    auto end = argv[1] + std::strlen(argv[1]);
    auto r = std::from_chars(argv[1], end, seed);
    if (r.ec != std::errc{} || r.ptr != end)
      return 2;
  }
  std::fputs(
      "seed,type,profile,round,batch,written,partial,invalid,range,different,"
      "reference_bytes,fff_bytes,fff_first,reference_ns,fff_ns",
      stdout);
  std::puts(writers == 3 ? ",overwrite_position,overwrite_ns" : "");
  measure<float>("float", seed);
  measure<double>("double", seed);
  measure<int32_t>("int32", seed);
  measure<uint32_t>("uint32", seed);
  measure<int64_t>("int64", seed);
  measure<uint64_t>("uint64", seed);
  measure<float>("float", seed, true);
  measure<double>("double", seed, true);
}
