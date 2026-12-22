#ifndef FFF_C_H
#define FFF_C_H

#include <float.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
// Only compiler-provided freestanding headers are needed in FFF_NO_STD.
#ifdef FFF_NO_STD
enum { FFF_EINVAL = 1, FFF_ERANGE = 2, FFF_EOVERFLOW = 3 };
#if defined(__clang__) && __clang_major__ >= 11
#define FFF_COPY __builtin_memcpy_inline
#else
#define FFF_COPY __builtin_memcpy
#endif
#else
#include <errno.h>
#include <string.h>
enum { FFF_EINVAL = EINVAL, FFF_ERANGE = ERANGE, FFF_EOVERFLOW = EOVERFLOW };
#define FFF_COPY memcpy
#endif

#if FLT_RADIX != 2 || FLT_MANT_DIG != 24 || DBL_MANT_DIG != 53 ||              \
    FLT_MAX_EXP != 128 || DBL_MAX_EXP != 1024
#error "fff requires IEEE binary32 and binary64"
#endif

#ifdef __cplusplus
static_assert(sizeof(double) == 8 && sizeof(float) == 4);
#else
_Static_assert(sizeof(double) == 8 && sizeof(float) == 4,
               "unexpected floating-point layout");
#endif
typedef struct {
  const char *ptr;
  int ec;
} fff_result;
typedef struct {
  char *ptr;
  int ec;
} fff_to_result;
enum {
  FFF_SCIENTIFIC = 1,
  FFF_FIXED = 4,
  FFF_GENERAL = 5,
  FFF_HEX = 8,
  FFF_NO_INFNAN = 16,
  FFF_JSON = 53,
  FFF_JSON_OR_INFNAN = 37,
  FFF_FORTRAN = 69,
  FFF_ALLOW_LEADING_PLUS = 128,
  FFF_SKIP_WHITE_SPACE = 256,
  FFF_JS_RULE = 512,
  FFF_JS_SLOPPY_RULE = 1024,
  FFF_JAVASCRIPT = FFF_JS_RULE | FFF_GENERAL | FFF_NO_INFNAN,
  FFF_JAVASCRIPT_SLOPPY = FFF_JS_SLOPPY_RULE | FFF_JAVASCRIPT
};
enum { FFF_UNPREDICTABLE_SIGN = 1, FFF_ASSUME_NEAREST = 2 };

#include "detail/config.h"

#ifdef __cplusplus
namespace fff_detail {
#endif

#include "detail/common.h"

// Reading numbers
#if defined(FFF_SWAR) || defined(FFF_INT_SWAR)
#include "detail/parse/swar.h"
#endif
#ifdef FFF_APPLE_NEON
#include "detail/parse/arm64.h"
#endif
#ifdef FFF_HAS_VECTOR
#include "detail/parse/vector.h"
#endif
#include "detail/parse/binary.h"
#include "detail/parse/scan.h"
#include "detail/parse/hex.h"
#include "detail/parse/decimal.h"
#include "detail/parse/integer_prefix.h"
#ifdef FFF_INT_AVX2
#include "detail/parse/integer64.h"
#endif
#include "detail/parse/short.h"
#include "detail/parse/integer.h"

// Writing numbers
#include "detail/format/digits.h"
#include "detail/format/integer.h"
#include "detail/format/rounding.h"
#if FFF_LITTLE
#include "detail/format/fixed.h"
#endif
#include "detail/format/floating.h"

#ifdef __cplusplus
} // namespace fff_detail
#define FFF_CORE(name) fff_detail::name
#define FFF_PARSED fff_detail::fff_parsed<char>
#else
#define FFF_CORE(name) name
#define FFF_PARSED fff_parsed
#endif

// Write into [first,last) without a terminator. EOVERFLOW leaves it unchanged.
// The overwrite variants may use the remaining capacity on success.
#define FFF_WRITE_FLOAT_API(name, type, bits, single, overwrite)               \
  static inline fff_to_result name(char *first, char *last, type x) {          \
    return FFF_CORE(fff_write_float)(first, last, FFF_CORE(bits)(x), single,   \
                                     overwrite);                               \
  }
FFF_WRITE_FLOAT_API(fff_to_chars_f64, double, fff_bits64, false, false)
FFF_WRITE_FLOAT_API(fff_to_chars_f32, float, fff_bits32, true, false)
FFF_WRITE_FLOAT_API(fff_to_chars_overwrite_f64, double, fff_bits64, false, true)
FFF_WRITE_FLOAT_API(fff_to_chars_overwrite_f32, float, fff_bits32, true, true)
#undef FFF_WRITE_FLOAT_API
#define FFF_WRITE_INTEGER_API(name, type, negative, overwrite)                 \
  static inline fff_to_result name##_base(char *first, char *last, type x,     \
                                          int base) {                          \
    bool neg = (negative);                                                     \
    uint64_t m = neg ? 0 - (uint64_t)x : (uint64_t)x;                          \
    return FFF_CORE(fff_write_integer)(first, last, m, neg, base,              \
                                       sizeof(x) <= 4, overwrite);             \
  }                                                                            \
  static inline fff_to_result name(char *first, char *last, type x) {          \
    return name##_base(first, last, x, 10);                                    \
  }
#define FFF_WRITE_API(suffix, type, negative)                                  \
  FFF_WRITE_INTEGER_API(fff_to_chars_##suffix, type, negative, false)          \
  FFF_WRITE_INTEGER_API(fff_to_chars_overwrite_##suffix, type, negative, true)
FFF_WRITE_API(i32, int32_t, x < 0)
FFF_WRITE_API(i64, int64_t, x < 0)
FFF_WRITE_API(u32, uint32_t, false)
FFF_WRITE_API(u64, uint64_t, false)
#undef FFF_WRITE_API
#undef FFF_WRITE_INTEGER_API

// Invalid input leaves *out unchanged. Floating range errors still store
// signed zero or infinity. No function modifies errno.
FFF_FORCE static inline fff_result
fff_from_chars_f64(const char *first, const char *last, double *out) {
  FFF_PARSED a =
      FFF_CORE(fff_floating)(first, last, false, FFF_GENERAL, '.', 0);
  if (a.ec != FFF_EINVAL)
    FFF_COPY(out, &a.bits, 8);
  fff_result r = {a.ptr, a.ec};
  return r;
}
FFF_FORCE static inline fff_result
fff_from_chars_f32(const char *first, const char *last, float *out) {
  FFF_PARSED a = FFF_CORE(fff_floating)(first, last, true, FFF_GENERAL, '.', 0);
  uint32_t bits = (uint32_t)a.bits;
  if (a.ec != FFF_EINVAL)
    FFF_COPY(out, &bits, 4);
  fff_result r = {a.ptr, a.ec};
  return r;
}
#define FFF_INT_API(suffix, type, limit, sign)                                 \
  FFF_FORCE static inline fff_result fff_from_chars_##suffix##_base(           \
      const char *first, const char *last, type *out, int base) {              \
    FFF_PARSED a =                                                             \
        FFF_CORE(fff_integer)(first, last, limit, sign, base, FFF_GENERAL);    \
    if (!a.ec) {                                                               \
      if (sign && a.bits > INT64_MAX)                                          \
        *out = (type)(-(int64_t)(~a.bits) - 1);                                \
      else                                                                     \
        *out = (type)a.bits;                                                   \
    }                                                                          \
    fff_result r = {a.ptr, a.ec};                                              \
    return r;                                                                  \
  }                                                                            \
  FFF_FORCE static inline fff_result fff_from_chars_##suffix(                  \
      const char *first, const char *last, type *out) {                        \
    return fff_from_chars_##suffix##_base(first, last, out, 10);               \
  }
FFF_INT_API(i64, int64_t, INT64_MAX, true)
FFF_INT_API(u64, uint64_t, UINT64_MAX, false)
FFF_INT_API(i32, int32_t, INT32_MAX, true)
FFF_INT_API(u32, uint32_t, UINT32_MAX, false)
#undef FFF_INT_API

#undef FFF_COPY
#undef FFF_APPLE_DIGITS
#undef FFF_VECTOR_DIGITS
#undef FFF_WRITE_CMOV
#undef FFF_WRITE_RARE
#undef FFF_WRITER_SAVE
#undef FFF_APPLE_NEON
#undef FFF_INT_AVX2
#undef FFF_INTEL_CLANG_AVX2
#undef FFF_INT_SWAR
#undef FFF_WASM_SWAR_FLOAT
#undef FFF_PARSED
#undef FFF_CORE
#undef FFF_DATA
#undef FFF_INLINE
#undef FFF_COLD_FN
#undef FFF_CX
#undef FFF_FORCE
#undef FFF_COLD
#undef FFF_CONSTANT
#undef FFF_IF
#undef FFF_TEMPLATE
#undef FFF_CHAR
#undef FFF_NARROW
#undef FFF_LITTLE
#undef FFF_RESULT
#undef FFF_RETURN
#undef FFF_HAS_VECTOR
#ifdef FFF_LOCAL_SWAR
#undef FFF_SWAR
#undef FFF_LOCAL_SWAR
#endif

#endif // FFF_C_H
