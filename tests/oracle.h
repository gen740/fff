#pragma once
#include <cfenv>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <fff/fff.h>
#include <string>
// The scalar syntax path avoids speculative loads and every accelerated prefix.
// Independently check accepted decimal values using libc under nearest
// rounding.
template <class T>
  requires std::is_floating_point_v<T>
fff::from_chars_result
reference(const char *p, const char *end, T &out,
          fff::chars_format fmt = fff::chars_format::general) {
  using F = fff::chars_format;
  auto mode = std::fegetround();
  if (mode != FE_TONEAREST)
    std::fesetround(FE_TONEAREST);
  auto r = fff::from_chars(p, end, out,
                           fmt == F::general ? F::general | F(1 << 16) : fmt);
  if (r.ptr != p && std::isfinite(out) && fmt != F::fortran) {
    std::string s(p, r.ptr);
    char *stop;
    T parsed;
    if constexpr (sizeof(T) == 4)
      parsed = std::strtof(s.c_str(), &stop);
    else
      parsed = std::strtod(s.c_str(), &stop);
    if (stop == s.c_str() + s.size())
      out = parsed;
  }
  if (mode != FE_TONEAREST)
    std::fesetround(mode);
  return r;
}
template <class T>
  requires std::is_integral_v<T>
fff::from_chars_result reference(const char *p, const char *end, T &out,
                                 int base = 10) {
  auto r = std::from_chars(p, end, out, base);
  return {r.ptr, r.ec};
}
