#ifdef FFF_COMPARE8
#include "reference/v8/fast_float/fast_float.h"
#else
#include "reference/v9/fast_float/fast_float.h"
#endif
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fff/fff.h>
#include <fstream>
#include <random>
#include <string>
#include <string_view>
#include <vector>

using namespace std;
#ifdef FFF_FLOAT
using Value = float;
#elif defined(FFF_INT32)
using Value = int32_t;
#elif defined(FFF_UINT32)
using Value = uint32_t;
#elif defined(FFF_INT)
using Value = int64_t;
#elif defined(FFF_UINT)
using Value = uint64_t;
#else
using Value = double;
#endif
using Bits = conditional_t<sizeof(Value) == 4, uint32_t, uint64_t>;
template <bool custom>
#ifdef FFF_BOUNDARY
[[gnu::noinline]]
#else
[[gnu::always_inline]] inline
#endif
auto convert(const char *p, const char *end, Value &v) {
  if constexpr (custom)
    return fff::from_chars(p, end, v);
  else
    return fast_float::from_chars(p, end, v);
}
struct Batch {
  string storage;
  string_view data;
  vector<size_t> ends;
  void add(const string &s) {
    storage += s;
    ends.push_back(storage.size());
    storage += ',';
  }
  void validate() const {
    auto p = data.data(), last = p + data.size();
    for (auto off : ends) {
      for (auto end : {data.data() + off, last}) {
        Value a = 42, b = 42;
        auto x = fast_float::from_chars(p, end, a);
        auto y = fff::from_chars(p, end, b);
        if (x.ec != y.ec || x.ptr != data.data() + off || x.ptr != y.ptr ||
            bit_cast<Bits>(a) != bit_cast<Bits>(b))
          abort();
      }
      p = data.data() + off + 1;
    }
  }
};
template <bool stream, bool custom>
[[gnu::noinline]] uint64_t parse(const Batch &batch) {
  auto p = batch.data.data(), last = p + batch.data.size();
  uint64_t sum = 0;
  for (size_t i = 0; i < batch.ends.size(); ++i) {
    auto end = stream ? last : batch.data.data() + batch.ends[i];
    Value v = 0;
    auto r = convert<custom>(p, end, v);
    sum += bit_cast<Bits>(v) + unsigned(r.ec);
    p = r.ptr + 1;
  }
  return sum + size_t(p - batch.data.data());
}
template <bool stream>
void measure(const string &name, const vector<Batch> &batches, int repeats,
             mt19937_64 &order) {
  using Clock = chrono::steady_clock;
  for (int round = -1; round < repeats; round++) {
    for (size_t i = 0; i < batches.size(); i++) {
      auto &b = batches[i];
      bool reverse = order() & 1;
      double ns[2];
      uint64_t sum[2];
      for (bool custom : {reverse, !reverse}) {
        auto run = custom ? parse<stream, true> : parse<stream, false>;
#ifdef __wasm__
        // Amortize a coarse host clock. Report the last pass checksum.
        int passes = name == "million" ? 1 : (name == "long" ? 256 : 32);
        auto start = Clock::now();
        for (int pass = 0; pass < passes; pass++) {
          asm volatile("" ::: "memory");
          sum[custom] = run(b);
          asm volatile("" : : "r"(sum[custom]) : "memory");
        }
        ns[custom] =
            chrono::duration<double, nano>(Clock::now() - start).count() /
            (passes * b.ends.size());
#else
        auto start = Clock::now();
        sum[custom] = run(b);
        ns[custom] =
            chrono::duration<double, nano>(Clock::now() - start).count() /
            b.ends.size();
#endif
      }
      if (sum[0] != sum[1])
        abort();
      if (round >= 0)
        printf("%s,%s,%d,%zu,%d,%zu,%zu,%.6f,%.6f,%llu\n", name.c_str(),
               stream ? "stream" : "single", round, i, int(reverse),
               b.ends.size(), b.ends.back() + 1 - b.ends.size(), ns[0], ns[1],
               (unsigned long long)sum[0]);
    }
  }
}
#ifdef FFF_C_BENCH
#include "kernels.h"
#endif
int main(int argc, char **argv) {
  int repeats = argc > 1 ? stoi(argv[1]) : 7;
  mt19937_64 rng(740), order(741);
  auto digits = [&](int n) {
    string s(1, char('1' + rng() % 9));
    while (--n)
      s += char('0' + rng() % 10);
    return s;
  };
  auto generate = [&](int k) {
    string s = rng() % 2 ? "-" : "";
    if (k == 3) {
      s += digits(17);
      s.insert(s.size() - 1 - rng() % 16, ".");
      return s;
    }
    if (k == 4)
      return s + "0." + digits(1024 + rng() % 1024);
    s += digits(1 + rng() % (k == 1 ? 14 : 6));
    if (k != 1)
      s += "." + digits(1 + rng() % 7);
    if (k == 2) {
      s += (rng() % 2 ? "e+" : "E-");
      s += to_string(rng() % 200);
    }
    return s;
  };
#ifdef FFF_C_BENCH
  puts("case,mode,round,batch,kernel,ns");
#else
  puts("case,mode,round,batch,fff_first,count,bytes,fast_float,fff,checksum");
#endif
#ifdef FFF_LENGTHS
  for (int length = 3; length <= 20; length++) {
    string name = to_string(length);
    int k = -1;
#else
  int k = -1;
#if defined(FFF_INT) || defined(FFF_UINT) || defined(FFF_INT32) || defined(FFF_UINT32)
#if defined(FFF_INT32) || defined(FFF_UINT32)
  for (string name : {"small", "random32", "mixed", "overflow"}) {
#elif defined(FFF_INT_EXTENDED)
  for (string name : {"small", "wide", "random64", "mixed", "overflow"}) {
#else
  for (string name : {"small", "wide", "random64"}) {
#endif
#elif defined(FFF_AXES)
  for (string name :
       {"digits6",  "digits10", "digits15", "digits16", "digits17", "digits18",
        "digits19", "digits20", "exp-300",  "exp-22",   "exp-1",    "exp0",
        "exp9",     "exp22",    "exp300",   "positive", "negative", "point1",
        "point4",   "point8",   "point12",  "point16",  "length4",  "length8",
        "length12", "length15", "length16", "length17", "length18", "length19",
        "length20", "length21", "length22", "length24"}) {
#else
  for (string name : {"short", "integer", "exponent", "digits17", "long",
                      "mixed", "million", "geo"
#ifdef FFF_ROUNDTRIP
                      ,
                      "shortest"
#endif
       }) {
#endif
    ++k;
#endif
    vector<Batch> batches;
    size_t width = name == "long" ? 64 : 4096;
#ifdef __wasm__
    if (k == 6)
      width = 65536;
#endif
    auto add = [&](const string &s) {
      if (batches.empty() || batches.back().ends.size() == width)
        batches.emplace_back();
      batches.back().add(s);
    };
#ifdef FFF_LENGTHS
    for (size_t i = 0; i < width * 8; i++) {
      bool neg = length >= 4 && (rng() & 1);
      auto value = digits(length - 1 - neg);
      value.insert(1 + rng() % (value.size() - 1), ".");
      add(neg ? "-" + value : value);
    }
#else
#if defined(FFF_INT) || defined(FFF_UINT) || defined(FFF_INT32) || defined(FFF_UINT32)
    for (size_t i = 0; i < 65536; i++) {
      if (name == "random64" || name == "random32")
        add(to_string(Value(rng())));
      else {
        string sign;
        if constexpr (is_signed_v<Value>)
          if (rng() & 1)
            sign = "-";
        if (name == "overflow")
          add(sign + digits(96 + rng() % 96));
        else if (name == "mixed")
          add(sign + digits(1 + rng() % (sizeof(Value) == 4 ? 9 : 18)));
        else
          add(sign + digits(k == 0 ? 1 + rng() % 9 : 10 + rng() % 9));
      }
    }
#elif defined(FFF_AXES)
    width = 4096;
    for (size_t i = 0; i < 32768; i++) {
      bool neg = rng() & 1;
      int count = 17, pos = 1 + rng() % 16;
      string suffix;
      if (name.starts_with("digits")) {
        count = stoi(name.substr(6));
        pos = 1 + rng() % (count - 1);
      }
      if (name.starts_with("exp"))
        suffix = "e" + name.substr(3);
      if (name.starts_with("point"))
        pos = stoi(name.substr(5));
      if (name == "negative" || name == "positive")
        neg = name == "negative";
      if (name.starts_with("length")) {
        count = stoi(name.substr(6)) - 1 - neg;
        pos = 1 + rng() % (count - 1);
      }
      string s = digits(count);
      s.insert(pos, ".");
      add((neg ? "-" : "") + s + suffix);
    }
#else
#ifdef FFF_ROUNDTRIP
    if (k == 8) {
      for (int i = 0; i < 65536;) {
        Value v = bit_cast<Value>(Bits(rng()));
        if (!isfinite(v))
          continue;
        char buf[64];
        auto r = to_chars(buf, buf + 64, v, chars_format::general);
        if (r.ec != errc{})
          abort();
        Value x{};
        auto check = fff::from_chars(buf, r.ptr, x);
        if (check.ptr != r.ptr || check.ec != errc{} ||
            bit_cast<Bits>(x) != bit_cast<Bits>(v))
          abort();
        add(string(buf, r.ptr));
        ++i;
      }
    } else
#endif
        if (k == 7) {
      if (argc < 3)
        continue;
      ifstream in(argv[2]);
      string s;
      while (in >> s)
        add(s);
      if (batches.empty())
        return 1;
    } else
      for (size_t i = 0; i < (k == 6 ? 1048576 : width * 16); i++)
        add(generate(k == 5 ? rng() % 4 : k == 6 ? 0 : k));
#endif
#endif
    // Each stream call sees the rest of the continuous corpus, even across
    // batches.
    string corpus;
    for (auto &b : batches)
      corpus += b.storage;
    size_t offset = 0;
    for (auto &b : batches) {
      b.data = string_view(corpus).substr(offset);
      offset += b.storage.size();
      b.validate();
    }
#ifdef FFF_RANGE_AUDIT
    for (size_t i = 0; i < batches.size(); ++i) {
      auto &b = batches[i];
      auto p = b.data.data();
      unsigned errors = 0;
      for (auto off : b.ends) {
        Value x;
        auto r = fff::from_chars(p, b.data.data() + off, x);
        errors += r.ec == errc::result_out_of_range;
        p = r.ptr + 1;
      }
      if (errors)
        fprintf(stderr, "%s,%zu,%u\n", name.c_str(), i, errors);
    }
#else
#ifdef FFF_C_BENCH
    compare_c<false>(name,batches,repeats,order);
    compare_c<true>(name,batches,repeats,order);
#else
    measure<false>(name, batches, repeats, order);
    measure<true>(name, batches, repeats, order);
#endif
#endif
  }
}
