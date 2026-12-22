#include "caller.h"
#include <bit>
#include <type_traits>
#ifdef BENCH_FAST_FLOAT
#include "../../reference/v9/fast_float/fast_float.h"
namespace parser = fast_float;
#else
#include <fff/fff.h>
namespace parser = fff;
#endif
// Each object has its own copy of the inline functions and lookup tables.
namespace VARIANT {
template <class T>
static inline __attribute__((always_inline)) uint64_t read(const char *data,
                                                           const Span *s,
                                                           size_t n) {
  uint64_t sum = 0;
  for (size_t i = 0; i < n; ++i) {
    T value = 42;
    auto p = data + s[i].start;
    auto r = parser::from_chars(p, p + s[i].length, value);
    using U = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
    sum += std::bit_cast<U>(value) + uint64_t(r.ptr - p) + unsigned(r.ec);
  }
  return sum;
}
#define EMIT(T, name)                                                          \
  __attribute__((noinline)) uint64_t name(const char *d, const Span *s,        \
                                          size_t n) {                          \
    return read<T>(d, s, n);                                                   \
  }
EMIT(float, fp32)
EMIT(double, fp64)
EMIT(int64_t, i64)
EMIT(uint64_t, u64)
} // namespace VARIANT
