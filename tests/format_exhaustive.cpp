// Optional exhaustive binary32 test. Excludes NaNs and infinities, which have
// explicit tests in format.cpp. Each worker owns a contiguous range at a time.
#include <atomic>
#include <bit>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fff/fff.h>
#include <thread>
#include <vector>

int main() {
  std::atomic<unsigned> next{};
  auto run = [&] {
    char a[20], b[20], c[20];
    for (;;) {
      unsigned chunk = next++;
      if (chunk >= 2 * 2040)
        return;
      uint32_t first = ((chunk % 2040) << 20) | ((chunk / 2040) << 31);
      for (uint32_t i = first; i < first + (1u << 20); ++i) {
        float v = std::bit_cast<float>(i);
        std::memset(a, '!', sizeof a);
        c[19] = '!';
        auto o = fff::to_chars_overwrite(c, c + 19, v);
        auto x = fff::to_chars(a, a + 19, v);
        auto y = std::to_chars(b, b + sizeof b, v);
        if (!x || y.ec != std::errc{} || y.ptr - b != x.ptr - a ||
            std::memcmp(a, b, y.ptr - b) || !o || o.ptr - c != y.ptr - b ||
            std::memcmp(c, b, y.ptr - b) || c[19] != '!' ||
            std::memcmp(x.ptr, "!!!!!!!!!!!!!!!!!!!!", a + sizeof a - x.ptr)) {
          std::fprintf(stderr, "binary32 mismatch at 0x%08x (%a)\n", i,
                       double(v));
          std::abort();
        }
      }
    }
  };
  std::vector<std::thread> threads;
  for (unsigned i = 0; i < 8; ++i)
    threads.emplace_back(run);
  for (auto &t : threads)
    t.join();
  std::puts("All 4,278,190,080 finite binary32 outputs match std::to_chars");
}
