#pragma once
#include <cstddef>
#include <cstdint>

struct Span {
  std::size_t start, length;
};
using Reader = std::uint64_t(const char *, const Span *, std::size_t);
