// Time both default writers on the same values. Compare every output byte
// outside the timers. All buffers are independent and have 32 bytes.
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fff/fff.h>
#include <numeric>
#include <random>
#include <vector>

namespace {
constexpr size_t width = 1000;
struct Slot {
  char bytes[32];
};
template <class T, bool custom>
[[gnu::noinline]] uint64_t write_batch(const T *x, Slot *dst,
                                       uint8_t *lengths) {
  uint64_t sum = 0;
  for (size_t i = 0; i < width; i++) {
    auto p = dst[i].bytes;
    auto r = [&]() {
      if constexpr (custom)
        return fff::to_chars(p, p + 32, x[i]);
      else
        return std::to_chars(p, p + 32, x[i]);
    }();
    lengths[i] = uint8_t(r.ptr - p);
    sum += uint64_t(r.ptr - p) + unsigned(r.ec);
  }
  return sum;
}
template <class T> void measure(const char *label) {
  std::mt19937_64 rng(740);
  std::vector<T> values;
  values.reserve(width * 1000);
  while (values.size() < width * 1000) {
    if constexpr (std::is_integral_v<T>) {
      uint64_t lo = 1;
      for (int k = int(rng() % 19); k; --k)
        lo *= 10;
      uint64_t hi = std::min<uint64_t>(lo * 10, 1ULL << 63);
      T x = T(lo + rng() % (hi - lo));
      values.push_back(rng() & 1 ? -x : x);
    } else {
      using U = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
      T x = std::bit_cast<T>(U(rng()));
      if (std::isfinite(x))
        values.push_back(x);
    }
  }
  std::array<int, 1000> indices;
  std::iota(indices.begin(), indices.end(), 0);
  std::mt19937_64 order(741);
  Slot output[2][width];
  using Clock = std::chrono::steady_clock;
  for (int round = -1; round < 9; round++) {
    std::shuffle(indices.begin(), indices.end(), order);
    for (int batch : indices) {
      const T *x = values.data() + width * batch;
      memset(output, 0, sizeof output);
      long long ns[2];
      uint64_t sum[2];
      uint8_t lengths[2][width];
      unsigned first = order() & 1;
      for (unsigned id : {first, first ^ 1u}) {
        auto fn = id ? write_batch<T, true> : write_batch<T, false>;
        auto start = Clock::now();
        sum[id] = fn(x, output[id], lengths[id]);
        ns[id] = std::chrono::duration_cast<std::chrono::nanoseconds>(
                     Clock::now() - start)
                     .count();
      }
      if (sum[0] != sum[1] || memcmp(lengths[0], lengths[1], width))
        std::abort();
      // Scratch bytes beyond the returned pointer are not output.
      for (size_t i = 0; i < width; ++i)
        if (memcmp(output[0][i].bytes, output[1][i].bytes, lengths[0][i]))
          std::abort();
      if (round >= 0)
        std::printf("%s,%d,%d,%lld,%lld\n", label, round, batch, ns[0], ns[1]);
    }
  }
}
} // namespace
int main() {
  puts("type,round,batch,std_ns,fff_ns");
  measure<int64_t>("int64");
  measure<float>("float");
  measure<double>("double");
}
