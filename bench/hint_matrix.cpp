// Compare public APIs on identical inputs. Timing and audit use separate loops.
#include "fuzz_corpus.h"
#include "reference/v9/fast_float/fast_float.h"
#include <array>
#include <bit>
#include <cfenv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace {
using H = fff::performance_hints;
using FH = fast_float::performance_hints;
using Clock = std::chrono::steady_clock;
constexpr size_t width = 1000, batches = 1000, count = batches * width;
constexpr unsigned rounds = 9;
struct Range {
  uint32_t start, len;
};
struct Corpus {
  std::vector<char> bytes;
  std::vector<Range> spans;
  size_t negative = 0, switches = 0, short_ok = 0, range = 0, partial = 0,
         invalid = 0;
  bool last_negative = false;
  template <class T> void make(bool small) {
    bytes.reserve(24 * count);
    spans.reserve(count);
    constexpr perf::Maker make_number = []() -> perf::Maker {
      if constexpr (std::is_integral_v<T>)
        return perf::number<T, 10>;
      else
        return perf::number<T, fff::chars_format::general>;
    }();
    perf::inputs(
        make_number, count,
        [](size_t, const auto &) {},
        [&](const std::string &s) {
          const char *first = s.data(), *last = first + s.size();
          T v = 42;
          auto r = fff::from_chars(first, last, v);
          invalid += r.ec == std::errc::invalid_argument;
          range += r.ec == std::errc::result_out_of_range;
          partial += r && r.ptr != last;
          short_ok += s.size() <= 8 && r && r.ptr == last &&
                      s.find_first_not_of("0123456789.-") == s.npos;
          bool neg = !s.empty() && s.front() == '-';
          negative += neg;
          switches += !spans.empty() && neg != last_negative;
          last_negative = neg;
          spans.push_back({uint32_t(bytes.size()), uint32_t(s.size())});
          bytes.insert(bytes.end(), s.begin(), s.end());
        },
        fuzz_default_seed, small ? H::short_numbers : H::none);
    const auto balanced = [](size_t n) {
      return count * 49 / 100 <= n && n <= count * 51 / 100;
    };
    const bool signs_ok = std::is_unsigned_v<T>
                              ? negative == 0 && switches == 0
                              : balanced(negative) && balanced(switches);
    if (range > count / 10 || (small && short_ok < count * 9 / 10) ||
        !signs_ok) {
      std::fprintf(stderr,
                   "invalid corpus: %zu short, %zu negative, %zu sign "
                   "transitions, %zu range\n",
                   short_ok, negative, switches, range);
      std::abort();
    }
  }
};

template <class T, unsigned h, bool advanced, bool custom>
[[gnu::always_inline]] inline auto convert(const char *p, const char *end,
                                           T &v) {
  if constexpr (h == 0) {
    if constexpr (custom && advanced)
      return fff::from_chars_advanced(p, end, v, fff::parse_options{});
    else if constexpr (custom)
      return fff::from_chars(p, end, v);
    else if constexpr (advanced)
      return fast_float::from_chars_advanced(p, end, v,
                                             fast_float::parse_options{});
    else
      return fast_float::from_chars(p, end, v);
  } else if constexpr (custom) {
    if constexpr (advanced)
      return fff::from_chars_advanced<H(h)>(p, end, v, fff::parse_options{});
    else
      return fff::from_chars<H(h)>(p, end, v);
  } else {
    if constexpr (advanced)
      return fast_float::from_chars_advanced<FH(h)>(
          p, end, v, fast_float::parse_options{});
    else
      return fast_float::from_chars<FH(h)>(p, end, v);
  }
}

template <class T>
using Bits = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
template <class T, unsigned h, bool advanced, bool custom>
[[gnu::noinline]] uint64_t parse(const char *bytes, const Range *span) {
  uint64_t sum = 0;
  for (size_t i = 0; i < width; i++) {
    const char *p = bytes + span[i].start;
    T v = 42;
    auto r = convert<T, h, advanced, custom>(p, p + span[i].len, v);
    sum += std::bit_cast<Bits<T>>(v) + uint64_t(r.ptr - p) + unsigned(r.ec);
  }
  return sum;
}
template <class T, unsigned h, bool advanced> void audit(const Corpus &c) {
  size_t i = 0;
  for (auto [start, n] : c.spans) {
    const char *p = c.bytes.data() + start;
    T a = 42, b = 42, d = 42;
    auto x = convert<T, h, advanced, false>(p, p + n, a);
    auto y = convert<T, h, advanced, true>(p, p + n, b);
    auto z = fff::from_chars(p, p + n, d);
    if (x.ec != y.ec || y.ec != z.ec || x.ptr != y.ptr || y.ptr != z.ptr ||
        std::bit_cast<Bits<T>>(a) != std::bit_cast<Bits<T>>(b) ||
        std::bit_cast<Bits<T>>(b) != std::bit_cast<Bits<T>>(d)) {
      std::fprintf(
          stderr,
          "mismatch, width %zu, hints %u, advanced %u, index %zu, bytes ",
          sizeof(T), h, unsigned(advanced), i);
      for (size_t k = 0; k < n; k++)
        std::fprintf(stderr, "%02x", unsigned((unsigned char)p[k]));
      std::abort();
    }
    ++i;
  }
}
using Kernel = uint64_t (*)(const char *, const Range *);
struct Pair {
  Kernel ff, fff;
  void (*check)(const Corpus &);
};
template <class T, bool advanced, size_t... I>
constexpr auto pairs(std::index_sequence<I...>) {
  return std::array{Pair{parse<T, I, advanced, false>,
                         parse<T, I, advanced, true>,
                         audit<T, I, advanced>}...};
}
template <class T, bool advanced>
void measure(const char *type, const Corpus &c, bool small) {
  constexpr bool integer = std::is_integral_v<T>;
  constexpr auto matrix =
      pairs<T, advanced>(std::make_index_sequence<integer ? 1 : 8>{});
  const unsigned first = small ? 4 : 0;
  const unsigned end = first + (integer ? 1 : 4);
  const char *api = advanced ? "advanced" : "from_chars";
  const char *profile = integer ? "decimal" : small ? "short" : "mixed";
  for (unsigned h = first; h < end; ++h) {
    matrix[h].check(c);
    std::fprintf(stderr, "%s,%s,%s,%u,%zu,%zu,%zu,%zu,%zu,%zu,%zu\n", type, api,
                 profile, h, count, c.short_ok, c.negative, c.switches, c.range,
                 c.partial, c.invalid);
  }
  // Each hint visits all batches, including the no-hint control on
  // the short corpus. Separate repeats of a batch by hundreds of other
  // batches. Consecutive visits trained one parser much more than the other
  // on Wasmtime. Keep the two libraries adjacent and randomize who starts.
  std::vector<unsigned> hints = {0};
  for (unsigned h = small ? first : 1; h < end; ++h)
    hints.push_back(h);
  std::mt19937_64 rng(741);
  std::array<unsigned, batches> indices;
  std::iota(indices.begin(), indices.end(), 0);
  struct Sample {
    long long ns[2];
  };
  std::vector<std::array<Sample, matrix.size()>> times(batches);
  for (int round = -1; round < int(rounds); ++round) {
    std::shuffle(indices.begin(), indices.end(), rng);
    std::shuffle(hints.begin(), hints.end(), rng);
    for (unsigned i = 0; i < batches; ++i) {
      for (unsigned j = 0; j < hints.size(); ++j) {
        unsigned h = hints[j];
        unsigned index = indices[(i + j * batches / hints.size()) % batches];
        const auto span = c.spans.data() + width * index;
        uint64_t sums[2];
        unsigned first_id = rng() & 1;
        for (unsigned id : {first_id, first_id ^ 1u}) {
          auto fn = id ? matrix[h].fff : matrix[h].ff;
          auto begin = Clock::now();
          sums[id] = fn(c.bytes.data(), span);
          auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                        Clock::now() - begin)
                        .count();
          if (ns <= 0)
            std::abort();
          times[index][h].ns[id] = ns;
        }
        if (sums[0] != sums[1])
          std::abort();
      }
    }
    if (round >= 0) {
      for (unsigned index : indices) {
        const auto &t = times[index];
        for (unsigned h = first; h < end; ++h)
          std::printf("%s,%s,%s,%u,%d,%u,%lld,%lld,%lld,%lld\n", type, api,
                      profile, h, round, index, t[0].ns[0], t[0].ns[1],
                      t[h].ns[0], t[h].ns[1]);
      }
    }
  }
}
template <class T> void run(const char *name) {
  for (bool small : {false, true}) {
    Corpus c;
    c.make<T>(small);
    measure<T, false>(name, c, small);
    measure<T, true>(name, c, small);
    if constexpr (std::is_integral_v<T>)
      break;
  }
}
} // namespace
int main(int argc, char **argv) {
  if (std::fegetround() != FE_TONEAREST)
    return 1;
  std::puts("type,api,profile,hints,round,batch,ff_control_ns,fff_control_ns,"
            "ff_ns,fff_ns");
  std::fprintf(stderr, "type,api,profile,hints,count,short_ok,negative,sign_"
                       "changes,range,partial,invalid\n");
  if (argc == 1) {
    run<float>("float");
    run<double>("double");
  } else if (argc == 2 && std::string_view(argv[1]) == "--integers") {
    run<int32_t>("int32");
    run<uint32_t>("uint32");
    run<int64_t>("int64");
    run<uint64_t>("uint64");
  } else {
    return 2;
  }
}
