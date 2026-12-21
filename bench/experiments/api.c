// Emit one externally visible function per API so the compiler keeps each path.
#include <fff/fff_c.h>
#define CHECK(T, S)                                                            \
  fff_result read_##S(const char *p, const char *q, T *x) {                    \
    return fff_from_chars_##S(p, q, x);                                        \
  }                                                                            \
  fff_to_result write_##S(char *p, char *q, T x) {                             \
    return fff_to_chars_##S(p, q, x);                                          \
  }                                                                            \
  fff_to_result overwrite_##S(char *p, char *q, T x) {                         \
    return fff_to_chars_overwrite_##S(p, q, x);                                \
  }
CHECK(double, f64)
CHECK(float, f32)
CHECK(int64_t, i64)
CHECK(uint64_t, u64)
CHECK(int32_t, i32)
CHECK(uint32_t, u32)
