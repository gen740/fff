// Compare the public, bounded APIs. Build with bench/zmij.sh.
#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fff/fff.h>
#include <limits>
#include <numeric>
#include <random>
#include <vector>
#include <zmij-to-chars.h>
#ifdef FFF_ZMIJ_SINGLE_TU
#include <zmij.cc>
#endif

namespace {
constexpr unsigned width = 1000, batches = 1000, rounds = 9;
struct Slot {
  char bytes[48];
};
static_assert(sizeof(Slot) >= zmij::double_buffer_size);

template <class T, bool custom>
[[gnu::noinline]] uint64_t write_batch(const T *x, Slot *out) {
  uint64_t sum = 0;
  for (unsigned i = 0; i < width; i++) {
    char *p = out[i].bytes;
    auto r = [&]() {
      if constexpr (custom)
        return fff::to_chars(p, p + sizeof(Slot), x[i]);
      else
        return zmij::to_chars(p, p + sizeof(Slot), x[i]);
    }();
    sum += uint64_t(r.ptr - p) + unsigned(r.ec);
  }
  // Both arrays escape, including when both writers are visible to the
  // compiler.
  asm volatile("" : : "r"(out) : "memory");
  return sum;
}

enum class Corpus { bits, identical, cents, unit, integer, mixed };

template <class T> void measure(Corpus mode, const char *name) {
  using U = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
  std::mt19937_64 rng(740), order(741);
  std::vector<T> values;
  values.reserve(width * batches);
  std::array<std::array<unsigned, 2>, batches> lengths{};
  unsigned different = 0, skipped = 0;
  while (values.size() < width * batches) {
    T v{};
    constexpr Corpus mix[] = {Corpus::bits, Corpus::cents, Corpus::unit,
                              Corpus::integer};
    switch (mode == Corpus::mixed ? mix[rng() & 3] : mode) {
    case Corpus::mixed:
      std::abort();
    case Corpus::bits:
    case Corpus::identical:
      do {
        v = std::bit_cast<T>(U(rng()));
      } while (!std::isfinite(v));
      break;
    case Corpus::cents:
      v = T(int64_t(rng() % 20000001) - 10000000) / 100;
      break;
    case Corpus::unit:
      v = std::ldexp(T(rng() >> (64 - std::numeric_limits<T>::digits)),
                     -std::numeric_limits<T>::digits);
      break;
    case Corpus::integer:
      v = T(int64_t(rng() % 20001) - 10000);
      break;
    }
    char a[48], b[48], c[48];
    auto m = zmij::to_chars(a, a + sizeof a, v);
    auto n = fff::to_chars(b, b + sizeof b, v);
    auto z = std::to_chars(c, c + sizeof c, v);
    auto roundtrip = [&](char *p, char *end) {
      T r{};
      auto fr = std::from_chars(p, end, r);
      return fr.ec == std::errc{} && fr.ptr == end &&
             std::bit_cast<U>(r) == std::bit_cast<U>(v);
    };
    if (m.ec != std::errc{} || !n || z.ec != std::errc{} ||
        n.ptr - b != z.ptr - c || std::memcmp(b, c, n.ptr - b) ||
        !roundtrip(a, m.ptr) || !roundtrip(b, n.ptr)) {
      std::fprintf(stderr, "Mismatch at %a (%s)\n", double(v), name);
      std::abort();
    }
    if (n.ptr - b != m.ptr - a || std::memcmp(b, a, n.ptr - b)) {
      if (mode == Corpus::identical) {
        ++skipped;
        continue;
      }
      ++different;
    }
    auto &lens = lengths[values.size() / width];
    lens[0] += unsigned(m.ptr - a);
    lens[1] += unsigned(n.ptr - b);
    values.push_back(v);
  }
  std::fprintf(stderr, "%s %s: %u different, %u skipped\n",
               sizeof(T) == 4 ? "float" : "double", name, different, skipped);
  std::array<unsigned, batches> indices;
  std::iota(indices.begin(), indices.end(), 0);
  Slot out[2][width]{};
  using Clock = std::chrono::steady_clock;
  for (int pass = -1; pass < int(rounds); ++pass) {
    std::shuffle(indices.begin(), indices.end(), order);
    for (auto batch : indices) {
      const T *x = values.data() + width * batch;
      long long ns[2];
      unsigned first = order() & 1;
      for (unsigned id : {first, first ^ 1u}) {
        auto fn = id ? write_batch<T, true> : write_batch<T, false>;
        auto start = Clock::now();
        auto len = fn(x, out[id]);
        auto stop = Clock::now();
        ns[id] =
            std::chrono::duration_cast<std::chrono::nanoseconds>(stop - start)
                .count();
        if (len != lengths[batch][id])
          std::abort();
      }
      if (pass >= 0)
        std::printf("%s,%s,%d,%u,%u,%lld,%lld\n",
                    sizeof(T) == 4 ? "float" : "double", name, pass, batch,
                    first, ns[0], ns[1]);
    }
  }
}
} // namespace
int main() {
  puts("type,input,round,batch,fff_first,zmij_ns,fff_ns");
  auto run = [](Corpus mode, const char *name) {
    measure<float>(mode, name);
    measure<double>(mode, name);
  };
  run(Corpus::bits, "bits");
  run(Corpus::identical, "identical");
  run(Corpus::cents, "cents");
  run(Corpus::unit, "unit");
  run(Corpus::integer, "integer");
  run(Corpus::mixed, "mixed");
}
