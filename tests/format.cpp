#include <cassert>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <fff/fff.h>
#include <random>
#include <string_view>

constexpr bool example() {
  char buf[8]{};
  auto a = fff::to_chars(buf, buf + 8, -255, 16);
  if (!a || std::string_view(buf, a.ptr) != "-ff")
    return false;
  auto b = fff::to_chars(a.ptr, buf + 8, 0.125);
  return b && b.ptr == buf + 8 && std::string_view(buf, 8) == "-ff0.125";
}
static_assert(example());
static_assert([] {
  char buf[32]{};
  auto a = fff::to_chars_overwrite(buf, buf + 32, -255, 16);
  if (!a || std::string_view(buf, a.ptr) != "-ff")
    return false;
  auto b = fff::to_chars_overwrite(a.ptr, buf + 32, 1.25);
  return b && std::string_view(buf, b.ptr) == "-ff1.25";
}());

template <class T> void check(T x, int base = 10, bool bounds = false) {
  char a[68], b[68];
  auto format = [&](char *end) {
    if constexpr (std::is_integral_v<T>)
      return fff::to_chars(a + 1, end, x, base);
    else
      return fff::to_chars(a + 1, end, x);
  };
  memset(a, '!', sizeof a);
  auto y = [&]() {
    if constexpr (std::is_integral_v<T>)
      return std::to_chars(b, b + sizeof b, x, base);
    else
      return std::to_chars(b, b + sizeof b, x);
  }();
  assert(y.ec == std::errc{});
  size_t n = size_t(y.ptr - b);
  if constexpr (std::is_floating_point_v<T>) {
    if (std::isnan(x)) {
      n = std::signbit(x) ? 4 : 3;
      memcpy(b, n == 4 ? "-nan" : "nan", n);
    }
  }
  auto z = format(a + 1 + n);
  assert(z && z.ptr == a + 1 + n && !memcmp(a + 1, b, n));
  assert(a[0] == '!' && a[1 + n] == '!');
  // A successful call can be followed by live data in the same buffer.
  memset(a, '!', sizeof a);
  auto fast = format(a + sizeof a);
  assert(fast && fast.ptr == z.ptr && !memcmp(a + 1, b, n));
  assert(a[0] == '!');
  for (char *p = fast.ptr; p != a + sizeof a; ++p)
    assert(*p == '!');
  if constexpr (std::is_floating_point_v<T>) {
    T r{};
    auto k = fff::from_chars(a + 1, z.ptr, r);
    assert(k && k.ptr == z.ptr);
    if (std::isnan(x))
      assert(std::isnan(r));
    else
      assert(!memcmp(&r, &x, sizeof x));
  }
  auto overwrite = [&](char *end) {
    if constexpr (std::is_integral_v<T>)
      return fff::to_chars_overwrite(a + 1, end, x, base);
    else
      return fff::to_chars_overwrite(a + 1, end, x);
  };
  // Exercise the exact fit and the block stores with unaligned output.
  for (size_t cap : {n, sizeof(a) - 2}) {
    memset(a, '!', sizeof a);
    auto out = overwrite(a + 1 + cap);
    assert(out && out.ptr == a + 1 + n && !memcmp(a + 1, b, n));
    assert(a[0] == '!' && a[1 + cap] == '!');
  }
  if (bounds) {
    memset(a, '!', sizeof a);
    for (size_t i = 0; i < n; i++) {
      auto bad = format(a + 1 + i);
      assert(bad.ec == std::errc::value_too_large && bad.ptr == a + 1 + i);
    }
    for (size_t i = 0; i < n; i++) {
      auto bad = overwrite(a + 1 + i);
      assert(bad.ec == std::errc::value_too_large && bad.ptr == a + 1 + i);
    }
    for (char c : a)
      assert(c == '!');
  }
}
template <class T> void edges() {
  using U = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
  using L = std::numeric_limits<T>;
  for (T x : {T(0), T(-0.), L::min(), L::max(), L::lowest(), L::denorm_min(),
              L::infinity(), -L::infinity(), L::quiet_NaN(), -L::quiet_NaN()})
    check(x, 10, true);
  for (int i = L::min_exponent - L::digits; i < L::max_exponent; ++i) {
    U bits = std::bit_cast<U>(std::ldexp(T(1), i));
    for (int j = -3; j <= 3; j++)
      check(std::bit_cast<T>(U(bits + j)), 10, true);
  }
  for (int i = L::min_exponent10 - 10; i <= L::max_exponent10; i++) {
    T x = T(std::pow(10., i));
    check(x, 10, true);
    check(std::nextafter(x, T(0)), 10, true);
    check(std::nextafter(x, L::infinity()), 10, true);
  }
  // Single significant digit at the fixed/scientific crossover,
  // halfway cases and integers whose shortest decimal loses units.
  for (int i = 1; i <= 9; ++i) {
    check(T(i / 10000.0), 10, true);
    check(T(i * 100000), 10, true);
  }
  // Straddle each binary exponent and decimal scale in the block writer.
  for (int e = -7; e <= L::digits - 2; ++e) {
    for (double scale : {100., 1000., 10000., 100000., 1000000.}) {
      T x = T(std::ceil(std::ldexp(scale, e)) / scale);
      check(x, 10, true);
      check(-x, 10, true);
      check(std::nextafter(x, T(0)), 10, true);
      check(std::nextafter(x, L::infinity()), 10, true);
    }
  }
  for (U bits = 1; bits < 32; ++bits) {
    check(std::bit_cast<T>(bits), 10, true);
    check(-std::bit_cast<T>(bits), 10, true);
  }
  for (T x : {T(1.25), T(10002000), T(123456792), T(1.2345678901234568e20),
              T(9999999), T(1e7), T(0.0001), T(1e16)}) {
    check(x, 10, true);
    check(-x, 10, true);
  }
}
int main() {
  edges<float>();
  edges<double>();
  // At the end of a full block the point itself spills into the last pair.
  check(3904696585486031.5, 10, true);
  // Dropping one leading zero brings the displaced digit back into the block.
  check(-911241.774168025, 10, true);
  // A shorter scientific spelling can round back to an integer near
  // a multiple of a million. Exercise both sides of the exclusion zone.
  for (int i : {9, 10, 17, 100, 999, 1000, 1073})
    for (int delta = -65; delta <= 65; ++delta) {
      auto value = float(i * 1000000 + delta);
      check(value, 10, true);
      check(-value, 10, true);
    }
  char buf[8];
  for (int base : {-1, 0, 1, 37}) {
    memset(buf, '!', sizeof buf);
    auto invalid = fff::to_chars_overwrite(buf, buf + 8, 42, base);
    assert(invalid.ec == std::errc::invalid_argument && invalid.ptr == buf);
    assert(!memcmp(buf, "!!!!!!!!", 8));
    auto bad = fff::to_chars(buf, buf + 8, 42, base);
    assert(bad.ec == std::errc::invalid_argument && bad.ptr == buf);
  }
  for (int base = 2; base <= 36; base++) {
    check(INT64_MIN, base, true);
    check(UINT64_MAX, base, true);
    check(INT32_MIN, base, true);
    check(UINT32_MAX, base, true);
    check(0, base, true);
    check(int8_t(-128), base, true);
    check(uint16_t(65535), base, true);
    check(-1, base, true);
  }
  for (uint64_t v = 1;; v *= 10) {
    for (int d = -1; d <= 1; d++)
      check(v + d, 10, true);
    if (v > UINT64_MAX / 10)
      break;
  }
  std::mt19937_64 rng(740);
  for (unsigned i = 0; i < 1000000; i++) {
    auto x = rng();
    check(std::bit_cast<double>(x));
    check(std::bit_cast<float>(uint32_t(x)));
    check(int32_t(x));
    check(uint32_t(x));
    check(int64_t(x));
    check(x);
    check(x, 2 + i % 35);
  }
  std::puts("to_chars: boundaries and 7,000,000 random conversions passed");
}
