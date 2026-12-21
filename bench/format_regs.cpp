// Compile each writer separately so inline definitions never cross variants.
#include <cstdint>
struct Slot {
  char bytes[48];
};
constexpr unsigned width = 1000;
using Kernel = uint64_t (*)(const void *, Slot *);
#ifdef FFF_VARIANT
#include <fff/fff.h>
template <class T>
[[gnu::noinline, gnu::aligned(64)]] static uint64_t convert(const void *src,
                                                            Slot *out) {
  const T *v = static_cast<const T *>(src);
  uint64_t len = 0;
  for (unsigned i = 0; i < width; i++) {
    char *p = out[i].bytes;
    auto r = fff::to_chars(p, p + 48, v[i]);
    len += uint64_t(r.ptr - p) + unsigned(r.ec);
  }
  __asm__ volatile("" ::"r"(out) : "memory");
  return len;
}
extern "C" Kernel FFF_VARIANT(bool single) {
  return single ? convert<float> : convert<double>;
}
#else
#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <numeric>
#include <random>
#include <type_traits>
#include <vector>
#define WRITER(name) extern "C" Kernel name(bool);
#include "writers.inc"
#undef WRITER
struct Writer {
  const char *name;
  Kernel (*get)(bool);
};
constexpr Writer writers[] = {
#define WRITER(name) {#name, name},
#include "writers.inc"
#undef WRITER
};
constexpr size_t variants = std::size(writers);
using Clock = std::chrono::steady_clock;
enum Input { bits, cents, unit, integer, mixed, point };
const char *names[] = {"bits", "cents", "unit", "integer", "mixed", "point"};
template <class T> void run(Input kind, int batches, int rounds) {
  using U = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
  std::mt19937_64 rng(740), order(741);
  std::vector<T> input(size_t(batches) * width);
  for (T &v : input) {
    switch (kind == mixed ? Input(rng() & 3) : kind) {
    case bits:
      do {
        v = std::bit_cast<T>(U(rng()));
      } while (!std::isfinite(v));
      break;
    case cents:
      v = T(int64_t(rng() % 20000001) - 10000000) / 100;
      break;
    case unit:
      v = std::ldexp(T(rng() >> (64 - std::numeric_limits<T>::digits)),
                     -std::numeric_limits<T>::digits);
      break;
    case integer:
      v = T(int64_t(rng() % 20001) - 10000);
      break;
    case point:
      v = T(1) + T(rng() % 1000000) / T(37);
      break;
    default:
      std::abort();
    }
  }
  std::array<Kernel, variants> kernels;
  std::array<unsigned, variants> ids;
  for (unsigned k = 0; k < variants; k++) {
    kernels[k] = writers[k].get(sizeof(T) == 4);
    ids[k] = k;
  }
  std::vector<unsigned> indices(batches);
  std::iota(indices.begin(), indices.end(), 0);
  std::vector<uint64_t> total(batches);
  Slot ref[width], out[width];
  unsigned lengths[width];
  for (auto b : indices) {
    const T *x = input.data() + b * width;
    for (unsigned j = 0; j < width; j++) {
      char *p = ref[j].bytes;
      auto r = std::to_chars(p, p + 48, x[j]);
      if (r.ec != std::errc{})
        std::abort();
      lengths[j] = unsigned(r.ptr - p);
      total[b] += lengths[j];
    }
    for (auto k : ids) {
      memset(out, 0, sizeof out);
      if (kernels[k](x, out) != total[b])
        std::abort();
      for (unsigned j = 0; j < width; j++)
        if (memcmp(ref[j].bytes, out[j].bytes, lengths[j])) {
          std::fprintf(stderr, "%s %a mismatch\n", writers[k].name,
                       double(x[j]));
          std::abort();
        }
    }
  }
  for (int r = -1; r < rounds; ++r) {
    std::shuffle(indices.begin(), indices.end(), order);
    for (auto b : indices) {
      std::shuffle(ids.begin(), ids.end(), order);
      const T *x = input.data() + b * width;
      long long times[variants];
      for (auto k : ids) {
        auto fn = kernels[k];
        auto start = Clock::now();
        auto len = fn(x, out);
        auto end = Clock::now();
        if (len != total[b])
          std::abort();
        times[k] =
            std::chrono::duration_cast<std::chrono::nanoseconds>(end - start)
                .count();
      }
      if (r >= 0) {
        std::printf("%s,%s,%d,%u", sizeof(T) == 4 ? "float" : "double",
                    names[kind], r, b);
        for (auto ns : times)
          std::printf(",%lld", ns);
        std::puts("");
      }
    }
  }
}
int main(int argc, char **argv) {
  int batches = argc > 1 ? std::atoi(argv[1]) : 1000;
  int rounds = argc > 2 ? std::atoi(argv[2]) : 9;
  if (batches < 1 || rounds < 1)
    return 2;
  std::printf("type,input,round,batch");
  for (auto &w : writers)
    std::printf(",%s", w.name);
  std::puts("");
  for (auto k : {bits, cents, unit, integer, mixed, point}) {
    run<float>(k, batches, rounds);
    run<double>(k, batches, rounds);
  }
}
#endif
