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
  if constexpr (std::is_floating_point_v<T>) {
    T r{};
    auto k = fff::from_chars(a + 1, z.ptr, r);
    assert(k && k.ptr == z.ptr);
    if (std::isnan(x))
      assert(std::isnan(r));
    else
      assert(!memcmp(&r, &x, sizeof x));
  }
  if (bounds) {
    memset(a, '!', sizeof a);
    for (size_t i = 0; i < n; i++) {
      auto bad = format(a + 1 + i);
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
}
int main() {
  edges<float>();
  edges<double>();
  char buf[8];
  for (int base : {-1, 0, 1, 37}) {
    auto bad = fff::to_chars(buf, buf + 8, 42, base);
    assert(bad.ec == std::errc::invalid_argument && bad.ptr == buf);
  }
  for (int base = 2; base <= 36; base++) {
    check(INT64_MIN, base, true);
    check(UINT64_MAX, base, true);
    check(INT32_MIN, base, true);
    check(UINT32_MAX, base, true);
    check(0, base, true);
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
    check(int64_t(x));
    check(x, 2 + i % 35);
  }
  std::puts("to_chars: boundaries and 4,000,000 random conversions passed");
}
