// One translation unit per kernel. Compile as C11 with identical target flags.
#include <fff/fff_c.h>
#if defined(FFF_INT32)
#define CONVERT fff_from_chars_i32
typedef int32_t value_t;
#elif defined(FFF_UINT32)
#define CONVERT fff_from_chars_u32
typedef uint32_t value_t;
#elif defined(FFF_INT)
#define CONVERT fff_from_chars_i64
typedef int64_t value_t;
#elif defined(FFF_UINT)
#define CONVERT fff_from_chars_u64
typedef uint64_t value_t;
#elif defined(FFF_FLOAT)
#define CONVERT fff_from_chars_f32
typedef float value_t;
#else
#define CONVERT fff_from_chars_f64
typedef double value_t;
#endif
uint64_t KERNEL(const char *data, const char *last, const size_t *ends,
                size_t n) {
  const char *p = data;
  uint64_t sum = 0;
  for (size_t i = 0; i < n; i++) {
    value_t v = 0;
    fff_result r = CONVERT(p, ends ? data + ends[i] : last, &v);
    uint64_t bits = 0;
    memcpy(&bits, &v, sizeof v);
    sum += bits + (unsigned)r.ec;
    p = r.ptr + 1;
  }
  return sum + (size_t)(p - data);
}
