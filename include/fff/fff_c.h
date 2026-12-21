#ifndef FFF_C_H
#define FFF_C_H
#include <errno.h>
#include <float.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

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

#if defined(__GNUC__)
#define FFF_FORCE __attribute__((always_inline))
#define FFF_COLD __attribute__((noinline))
#else
#define FFF_FORCE
#define FFF_COLD
#endif

#ifdef __cplusplus
#include <bit>
#include <type_traits>
#define FFF_DATA inline constexpr
#define FFF_INLINE inline
#define FFF_CX constexpr
#define FFF_COLD_FN FFF_COLD constexpr
#define FFF_CONSTANT() std::is_constant_evaluated()
#define FFF_IF if constexpr
#define FFF_TEMPLATE template <class Char>
#define FFF_CHAR Char
#define FFF_NARROW (std::is_same_v<Char, char>)
#define FFF_RESULT fff_parsed<Char>
#else
#define FFF_DATA static const
#define FFF_INLINE static inline
#define FFF_CX static inline
#define FFF_COLD_FN FFF_COLD static
#define FFF_CONSTANT() false
#define FFF_IF if
#define FFF_TEMPLATE
#define FFF_CHAR char
#define FFF_NARROW true
#define FFF_RESULT fff_parsed
#endif
#if (defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__) ||  \
    defined(_WIN32)
#define FFF_LITTLE 1
#else
#define FFF_LITTLE 0
#endif

#if defined(FFF_PURE_C) && defined(FFF_INTRINSICS)
#error "FFF_PURE_C cannot be combined with FFF_INTRINSICS"
#endif
#if !defined(FFF_PURE_C) && !defined(FFF_DISABLE_SIMD) && FFF_LITTLE
#if defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>
#define FFF_HAS_VECTOR
#elif defined(__wasm_simd128__)
#include <wasm_simd128.h>
#define FFF_HAS_VECTOR
#elif defined(__SSSE3__)
#include <immintrin.h>
#define FFF_HAS_VECTOR
#elif defined(__SSE2__)
#include <immintrin.h>
#endif
#endif
#if defined(FFF_SWAR)
#undef FFF_HAS_VECTOR
#elif !defined(FFF_HAS_VECTOR) && !defined(FFF_DISABLE_SIMD) && FFF_LITTLE
#define FFF_SWAR
#define FFF_LOCAL_SWAR
#endif

#ifdef __cplusplus
namespace fff_detail {
#endif
#ifndef __cplusplus
typedef struct fff_parsed fff_parsed;
#endif
FFF_TEMPLATE
struct fff_parsed {
  const FFF_CHAR *ptr;
  int ec;
  uint64_t bits;
};
#define FFF_RETURN(p, e, v)                                                    \
  do {                                                                         \
    FFF_RESULT result = {(p), (e), (v)};                                       \
    return result;                                                             \
  } while (0)

FFF_CX bool fff_has(unsigned f, unsigned flag) { return (f & flag) != 0; }
// Both bit-count helpers have defined zero-input semantics.
FFF_CX unsigned fff_ctz(uint64_t v) {
#if defined(__GNUC__) && !defined(FFF_NO_BUILTINS)
  return v ? (unsigned)__builtin_ctzll(v) : 64;
#else
  if (!v)
    return 64;
  unsigned n = 0;
  while (!(v & 1)) {
    ++n;
    v >>= 1;
  }
  return n;
#endif
}
FFF_CX int fff_clz(uint64_t v) {
#if defined(__GNUC__) && !defined(FFF_NO_BUILTINS)
  return v ? __builtin_clzll(v) : 64;
#else
  if (!v)
    return 64;
  int n = 0;
  while (!(v >> 63)) {
    ++n;
    v <<= 1;
  }
  return n;
#endif
}
// All floating paths return object representations to both API layers.
FFF_INLINE uint64_t fff_bits64(double x) {
  uint64_t v;
  memcpy(&v, &x, 8);
  return v;
}
FFF_INLINE uint32_t fff_bits32(float x) {
  uint32_t v;
  memcpy(&v, &x, 4);
  return v;
}
typedef struct {
  uint64_t m;
  int n, point;
} fff_prefix;
FFF_CX fff_prefix fff_empty_prefix(void) {
  fff_prefix p = {0, 0, 0};
  return p;
}

// Select a tuned kernel only for a measured compiler and target.
// All other builds use the general vector, packed or scalar scanner.
#if defined(FFF_HAS_VECTOR) && defined(__APPLE__) && defined(__clang__) &&     \
    defined(__aarch64__) && defined(__ARM_FEATURE_DOTPROD) &&                  \
    !defined(FFF_PORTABLE) && !defined(FFF_INTRINSICS)
#define FFF_APPLE_NEON
#define FFF_INT_SWAR
#elif defined(FFF_HAS_VECTOR) && defined(__x86_64__) && defined(__AVX2__) &&   \
    (defined(__tune_corei7__) || defined(__tune_skylake__)) &&                 \
    !defined(FFF_PORTABLE)
#define FFF_INT_AVX2
#if defined(__clang__) && defined(__GNUC__) && !defined(FFF_INTRINSICS)
#define FFF_INT_XMM_WINDOW
#endif
#elif FFF_LITTLE && !defined(FFF_DISABLE_SIMD) &&                              \
    ((defined(FFF_SWAR) && defined(__APPLE__) && defined(__aarch64__) &&       \
      defined(__clang__)) ||                                                   \
     (defined(__wasm__) && !defined(FFF_INTRINSICS) &&                         \
      !defined(FFF_PORTABLE)))
#define FFF_INT_SWAR
#if defined(__wasm_simd128__) && defined(FFF_HAS_VECTOR)
#define FFF_WASM_SWAR_FLOAT
#endif
#endif

#if defined(FFF_SWAR) || defined(FFF_INT_SWAR)
#include "swar.h"
#endif
#ifdef FFF_APPLE_NEON
#include "arm64.h"
#endif
#ifdef FFF_HAS_VECTOR
#include "vector.h"
#endif
#include "binary.h"
#include "decimal.h"
#include "format.h"
#ifdef __cplusplus
}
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
  if (a.ec != EINVAL)
    memcpy(out, &a.bits, 8);
  fff_result r = {a.ptr, a.ec};
  return r;
}
FFF_FORCE static inline fff_result
fff_from_chars_f32(const char *first, const char *last, float *out) {
  FFF_PARSED a = FFF_CORE(fff_floating)(first, last, true, FFF_GENERAL, '.', 0);
  uint32_t bits = (uint32_t)a.bits;
  if (a.ec != EINVAL)
    memcpy(out, &bits, 4);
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
#undef FFF_APPLE_NEON
#undef FFF_INT_AVX2
#undef FFF_INT_XMM_WINDOW
#undef FFF_INT_SWAR
#undef FFF_WASM_SWAR_FLOAT
#undef FFF_INT_API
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
#endif
