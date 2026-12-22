// Optional long test. Cover every finite binary32 and sample binary64.
// NaNs and infinities have explicit tests in format.cpp.
#include <atomic>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fff/fff.h>
#include <limits>
#include <random>
#include <thread>
#include <vector>

template <class T> void check(T v) {
  constexpr int cap = sizeof(T) == 4 ? 19 : 27;
  char a[cap + 1], b[cap + 1], c[cap + 1];
  std::memset(a, '!', sizeof a);
  c[cap] = '!';
  auto o = fff::to_chars_overwrite(c, c + cap, v);
  auto x = fff::to_chars(a, a + cap, v);
  auto y = std::to_chars(b, b + sizeof b, v);
  if (!x || y.ec != std::errc{} || y.ptr - b != x.ptr - a ||
      std::memcmp(a, b, y.ptr - b) || !o || o.ptr - c != y.ptr - b ||
      std::memcmp(c, b, y.ptr - b) || c[cap] != '!' ||
      std::memcmp(x.ptr, "!!!!!!!!!!!!!!!!!!!!!!!!!!!!", a + sizeof a - x.ptr)) {
    std::fprintf(stderr, "binary%zu mismatch at %a\n", sizeof(T) * 8, double(v));
    std::abort();
  }
}

int main() {
  constexpr unsigned workers = 8;
  std::atomic<unsigned> next{};
  auto run = [&](unsigned id) {
    // Fixed streams per worker keep the sample independent of scheduling.
    std::mt19937_64 rng(1751 + id);
    for (unsigned i = id; i < 10000000; i += workers) {
      double x = double(i) / 100;
      check(x);
      check(-x);
      check(std::nextafter(x, 0.0));
      check(std::nextafter(-x, -std::numeric_limits<double>::infinity()));
    }
    for (unsigned i = id; i < 30000000; i += workers) {
      double x;
      do {
        x = std::bit_cast<double>(rng());
      } while (!std::isfinite(x));
      check(x);
      // Force integer exponents around the 16-digit block boundary.
      uint64_t fraction = rng() & ((1ULL << 52) - 1);
      uint64_t exponent = 1075 + rng() % 21;
      check(std::bit_cast<double>((exponent << 52) | fraction));
    }
    for (;;) {
      unsigned chunk = next++;
      if (chunk >= 2 * 2040)
        return;
      uint32_t first = ((chunk % 2040) << 20) | ((chunk / 2040) << 31);
      for (uint32_t i = first; i < first + (1u << 20); ++i)
        check(std::bit_cast<float>(i));
    }
  };
  std::vector<std::thread> threads;
  for (unsigned i = 0; i < workers; ++i)
    threads.emplace_back(run, i);
  for (auto &t : threads)
    t.join();
  std::puts("All 4,278,190,080 finite binary32 outputs and 100,000,000 "
            "binary64 samples match std::to_chars");
}
