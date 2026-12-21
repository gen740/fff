#include <algorithm>
using Kernel = uint64_t(const char *, const char *, const size_t *, size_t);
extern "C" {
#ifdef FFF_CANDIDATES
#define CANDIDATE(name) Kernel name;
#include FFF_CANDIDATES
#undef CANDIDATE
#else
Kernel whole;
Kernel pure, intrin, assembly, mask, stops, block, blockasm, matched, tuned;
#endif
}
template <bool stream>
void compare_c(const string &name, const vector<Batch> &batches, int repeats,
               mt19937_64 &rng) {
  struct Entry {
    const char *name;
    Kernel *run;
  };
  Entry order[] = {
#ifdef FFF_CANDIDATES
#define CANDIDATE(name) {#name, name},
#include FFF_CANDIDATES
#undef CANDIDATE
#else
      {"pure", pure},         {"intrin", intrin},   {"asm", assembly},
      {"mask", mask},         {"stops", stops},     {"block", block},
      {"blockasm", blockasm}, {"matched", matched}, {"tuned", tuned},
#if !defined(FFF_FLOAT) && !defined(FFF_INT) && !defined(FFF_UINT)
      {"whole", whole},
#endif
#endif
  };
  for (int round = -1; round < repeats; round++)
    for (size_t i = 0; i < batches.size(); ++i) {
      const auto &b = batches[i];
      const auto ref = parse<stream, false>(b);
      shuffle(begin(order), end(order), rng);
      for (auto entry : order) {
        const auto start = chrono::steady_clock::now();
        auto signature =
            entry.run(b.data.data(), b.data.data() + b.data.size(),
                      stream ? nullptr : b.ends.data(), b.ends.size());
        double ns =
            chrono::duration<double, nano>(chrono::steady_clock::now() - start)
                .count() /
            b.ends.size();
        if (signature != ref)
          abort();
        if (round >= 0)
          printf("%s,%s,%d,%zu,%s,%.5f\n", name.c_str(),
                 stream ? "stream" : "single", round, i, entry.name, ns);
      }
    }
}
