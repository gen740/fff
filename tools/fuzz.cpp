// Preview the performance corpus, or the general fuzz inputs without --type.
#include "../bench/fuzz_corpus.h"
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <fff/fff.h>
#include <limits>
#include <optional>
#include <string_view>
#include <utility>

namespace {
constexpr auto help =
    R"(Usage: ./fuzz [--type TYPE] [--seed N] [--count N] [options]

Print the generated inputs, one quoted string per line. Non-printable and
non-ASCII bytes use \xHH. With --type the seed replays the
type-specific timing corpus. Without it, preview the broad correctness corpus.

  --type TYPE    input (default), int32, uint32, int64, uint64, uint64_hex,
                 float, double, json, scientific, fixed, fortran
  --hint LIST    float or double only. Combine short_numbers, unpredictable_sign
                 and assume_round_to_nearest with commas (default none)
  --seed N       unsigned 64-bit decimal seed (default 740)
  --count N      number of generated inputs to inspect (default 10)
  --skip N       skip N inputs before inspecting (default 0)
  --filter KIND  only show whole, partial, invalid or range (requires --type)
  --length N     keep inputs of exactly N bytes after all mutations
  --stages       show the string before mutation -> actual parser input
  --to-chars     append the output for the parsed value, or skipped on error
  --full         disable the 120-byte preview limit
  --raw          write one complete input as raw bytes with no newline
  --help         show this help

Examples:
  ./fuzz --seed 740 --count 20
  ./fuzz --type int64 --seed 740 --stages
  ./fuzz --type float --seed 740 --count 20 --to-chars
  ./fuzz --type double --hint short_numbers,unpredictable_sign
  ./fuzz --type double --filter invalid --count 100
  ./fuzz --type int64 --filter whole --length 1 --count 1000
  ./fuzz --skip 7 --raw | od -An -tx1
)";
[[noreturn]] void fail(const char *reason) {
  std::fprintf(stderr, "fuzz: %s (try ./fuzz --help)\n", reason);
  std::exit(2);
}

template <class T> T number(std::string_view s) {
  T n{};
  auto end = s.data() + s.size();
  auto r = std::from_chars(s.data(), end, n);
  if (r.ec != std::errc{} || r.ptr != end)
    fail("expected an unsigned decimal number");
  return n;
}

using F = fff::chars_format;
using H = fff::performance_hints;

H hints(std::string_view list) {
  if (list == "none")
    return H::none;
  H h = H::none;
  for (;;) {
    auto comma = list.find(',');
    auto item = list.substr(0, comma);
    if (item == "unpredictable_sign")
      h |= H::unpredictable_sign;
    else if (item == "assume_round_to_nearest")
      h |= H::assume_round_to_nearest;
    else if (item == "short_numbers")
      h |= H::short_numbers;
    else
      fail("unknown performance hint");
    if (comma == list.npos)
      return h;
    list.remove_prefix(comma + 1);
  }
}
using Classifier = std::string_view (*)(const std::string &, std::string *);

template <class T, auto option, H hint = H::none>
std::string_view classify(const std::string &s, std::string *output) {
  T value{};
  auto end = s.data() + s.size();
  fff::from_chars_result r;
  if constexpr (hint == H::none)
    r = fff::from_chars(s.data(), end, value, option);
  else
    r = fff::from_chars<hint>(s.data(), end, value, option);
  if (r.ec == std::errc::invalid_argument)
    return "invalid";
  if (r.ec == std::errc::result_out_of_range)
    return "range";
  if (output) {
    char buf[48];
    auto written = [&] {
      if constexpr (std::is_integral_v<T>)
        return fff::to_chars(buf, buf + sizeof buf, value, option);
      else
        return fff::to_chars(buf, buf + sizeof buf, value);
    }();
    if (!written)
      fail("to_chars failed");
    output->assign(buf, written.ptr);
  }
  return r.ptr == end ? "whole" : "partial";
}

template <class T, size_t... I>
Classifier hinted(H hint, std::index_sequence<I...>) {
  constexpr Classifier table[] = {classify<T, F::general, H(I)>...};
  return table[unsigned(hint)];
}

struct Profile {
  Classifier label;
  perf::Maker make;
};
template <class T, auto option>
constexpr Profile profile{classify<T, option>, perf::number<T, option>};

Profile parser(std::string_view name) {
  if (name == "input")
    return {};
  if (name == "int64" || name == "i64")
    return profile<int64_t, 10>;
  if (name == "uint64" || name == "u64")
    return profile<uint64_t, 10>;
  if (name == "int32" || name == "i32" || name == "int")
    return profile<int32_t, 10>;
  if (name == "uint32" || name == "u32")
    return profile<uint32_t, 10>;
  if (name == "uint64_hex")
    return profile<uint64_t, 16>;
  if (name == "float" || name == "f32")
    return profile<float, F::general>;
  if (name == "double" || name == "f64")
    return profile<double, F::general>;
  if (name == "json")
    return profile<double, F::json>;
  if (name == "scientific")
    return profile<double, F::scientific>;
  if (name == "fixed")
    return profile<double, F::fixed>;
  if (name == "fortran")
    return profile<double, F::fortran>;
  fail("unknown type");
}

void quote(std::string_view s, bool full) {
  auto shown = full ? s : s.substr(0, 120);
  std::putchar('"');
  for (unsigned char c : shown) {
    if (c < 32 || c > 126)
      std::printf("\\x%02x", unsigned(c));
    else {
      if (c == '"' || c == '\\')
        std::putchar('\\');
      std::putchar(c);
    }
  }
  std::putchar('"');
  if (shown.size() != s.size())
    std::printf(" ... (%zu bytes total)", s.size());
}
} // namespace

int main(int argc, char **argv) {
  uint64_t seed = fuzz_default_seed;
  size_t count = 10, skip = 0;
  bool stages = false, full = false, raw = false, count_set = false;
  bool write_value = false;
  std::optional<size_t> length;
  Profile selected{};
  H hint = H::none;
  std::string_view filter;
  for (int i = 1; i < argc; ++i) {
    std::string_view arg = argv[i];
    auto value = [&]() -> std::string_view {
      if (++i == argc)
        fail("missing argument");
      return argv[i];
    };
    if (arg == "--help" || arg == "-h") {
      std::fputs(help, stdout);
      return 0;
    } else if (arg == "--seed")
      seed = number<uint64_t>(value());
    else if (arg == "--count" || arg == "-n") {
      count = number<size_t>(value());
      count_set = true;
    } else if (arg == "--skip")
      skip = number<size_t>(value());
    else if (arg == "--type")
      selected = parser(value());
    else if (arg == "--hint")
      hint = hints(value());
    else if (arg == "--length")
      length = number<size_t>(value());
    else if (arg == "--stages")
      stages = true;
    else if (arg == "--to-chars")
      write_value = true;
    else if (arg == "--full")
      full = true;
    else if (arg == "--raw")
      raw = true;
    else if (arg == "--filter") {
      filter = value();
      if (filter != "whole" && filter != "partial" && filter != "invalid" &&
          filter != "range")
        fail("unknown filter");
    } else
      fail("unknown option");
  }
  auto label = selected.label;
  if (hint != H::none) {
    if (label == profile<float, F::general>.label)
      label = hinted<float>(hint, std::make_index_sequence<8>{});
    else if (label == profile<double, F::general>.label)
      label = hinted<double>(hint, std::make_index_sequence<8>{});
    else
      fail("--hint requires --type float or --type double");
  }
  if (!filter.empty() && !label)
    fail("--filter requires a numeric type");
  if (write_value && (!label || raw))
    fail("--to-chars requires a numeric type and cannot be used with --raw");
  if (raw) {
    if (stages || length || !filter.empty() || (count_set && count != 1))
      fail("--raw writes one input and cannot be filtered or show stages");
    count = 1;
  }
  if (count > std::numeric_limits<size_t>::max() - skip)
    fail("skip plus count is too large");
  std::string original;
  size_t i = 0;
  perf::inputs(
      selected.make, skip + count,
      [&](size_t j, const std::string &s) {
        if (stages && j >= skip)
          original = s;
      },
      [&](const std::string &s) {
        if (i++ < skip || (length && s.size() != *length))
          return;
        if (raw) {
          std::fwrite(s.data(), 1, s.size(), stdout);
          return;
        }
        std::string output;
        auto kind = label ? label(s, write_value ? &output : nullptr)
                          : std::string_view{};
        if (!filter.empty() && kind != filter)
          return;
        if (label)
          std::printf("%-8.*s", int(kind.size()), kind.data());
        if (stages) {
          quote(original, full);
          std::fputs(" -> ", stdout);
        }
        quote(s, full);
        if (write_value) {
          if (output.empty())
            std::fputs("  skipped", stdout);
          else {
            std::fputs("  output ", stdout);
            quote(output, true);
          }
        }
        std::putchar('\n');
      },
      seed, hint);
  return std::fflush(stdout) || std::ferror(stdout) ? 1 : 0;
}
