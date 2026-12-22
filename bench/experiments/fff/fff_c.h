#ifndef FFF_C_H
#define FFF_C_H
#include <errno.h>
#include <float.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Hosted definitions for the shared parsing kernels and C++ API.
#define FFF_COPY memcpy
enum { FFF_EINVAL = EINVAL, FFF_ERANGE = ERANGE, FFF_EOVERFLOW = EOVERFLOW };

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
#include "detail/cpp/traits.h"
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

// Explicit experiments bypass automatic selection. Only enable validated
// schedules on the compiler/target family used to measure them.
#if !defined(FFF_NIBBLE) && !defined(FFF_PURE_C) && !defined(FFF_PORTABLE) &&  \
    !defined(FFF_INTRINSICS) && !defined(FFF_ASM) &&                           \
    !defined(FFF_DISABLE_SIMD) && !defined(FFF_SWAR) &&                        \
    !defined(FFF_EXPERIMENTAL_ASM) && !defined(FFF_STOPS) &&                   \
    !defined(FFF_MASK) && !defined(FFF_BLOCK64) && !defined(FFF_AVX512) &&     \
    !defined(FFF_PRODUCT) && !defined(FFF_XOR)
#if defined(__APPLE__) && defined(__clang__) && defined(__aarch64__) &&        \
    defined(__ARM_FEATURE_DOTPROD)
#define FFF_LOCAL_APPLE
#define FFF_STOPS 10
#ifndef FFF_PLANES
#define FFF_PLANES
#define FFF_LOCAL_PLANES
#endif
#ifndef FFF_RUN64
#define FFF_RUN64 4
#define FFF_LOCAL_RUN64
#endif
#ifndef FFF_OVERLAP
#define FFF_OVERLAP
#define FFF_LOCAL_OVERLAP
#endif
#define FFF_BLOCK64
#ifndef FFF_FUSED
#define FFF_FUSED
#define FFF_LOCAL_FUSED
#endif
#endif
#endif
#if defined(FFF_NIBBLE) && !defined(__aarch64__)
#error "FFF_NIBBLE requires AArch64"
#endif
#if defined(FFF_CHAIN) && defined(FFF_WHOLE)
#error "Choose one complete double kernel"
#endif
#if defined(FFF_RUN64) && (FFF_RUN64 < 1 || FFF_RUN64 > 4)
#error "FFF_RUN64 must be 1 through 4"
#endif
#if defined(FFF_INTRINSICS) && (FFF_RUN64 == 2 || FFF_RUN64 == 3)
#error "Choose FFF_RUN64=1 or 4 for the intrinsic loop"
#endif
#if defined(FFF_CHAIN) && !defined(FFF_PLANES)
#define FFF_PLANES
#define FFF_LOCAL_PLANES
#endif
#if (defined(FFF_CHAIN) || defined(FFF_WHOLE)) &&                              \
    (defined(FFF_INTRINSICS) || defined(FFF_PURE_C) || defined(FFF_SWAR) ||    \
     defined(FFF_DISABLE_SIMD))
#error "Complete double kernels require native SIMD and assembly"
#endif
#if defined(FFF_INTRINSICS) &&                                                 \
    (defined(FFF_ASM) || defined(FFF_EXPERIMENTAL_ASM) ||                      \
     defined(FFF_STOPS) || defined(FFF_BLOCK_ASM) || defined(FFF_XOR) ||       \
     defined(FFF_PRODUCT) || defined(FFF_PROBE))
#error "FFF_INTRINSICS excludes hand-written assembly"
#endif
#if defined(FFF_PURE_C) &&                                                     \
    (defined(FFF_BLOCK_ASM) || defined(FFF_PROBE) || defined(FFF_STOPS) ||     \
     defined(FFF_EXPERIMENTAL_ASM) || defined(FFF_PRODUCT) ||                  \
     defined(FFF_XOR) || defined(FFF_INTRINSICS) || defined(FFF_ASM))
#error "FFF_PURE_C cannot be combined with native kernels"
#endif
// The VEX-encoded prefix masks use BLSI/BLSR, ANDN and TZCNT.
#if defined(__x86_64__) &&                                                     \
    (defined(FFF_STOPS) || defined(FFF_EXPERIMENTAL_ASM)) &&                   \
    (!defined(__AVX__) || !defined(__BMI__))
#error "x86-64 FFF_STOPS and FFF_EXPERIMENTAL_ASM require AVX and BMI1"
#endif
#if defined(FFF_ASM) &&                                                        \
    (defined(FFF_SWAR) || defined(FFF_DISABLE_SIMD) || defined(FFF_MASK))
#error "FFF_ASM needs the native prefix scanner"
#endif
#if defined(FFF_ASM)
#if !defined(__GNUC__) ||                                                      \
    !((defined(__aarch64__) && defined(__ARM_FEATURE_DOTPROD)) ||              \
      (defined(__x86_64__) && defined(__AVX2__) && defined(__BMI__)))
#error                                                                         \
    "FFF_ASM requires GNU assembly and AArch64 dot product or x86-64 AVX2/BMI"
#endif
#define FFF_EXPERIMENTAL_ASM
#define FFF_LOCAL_KERNEL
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

#if !defined(FFF_INT_KERNEL) && !defined(FFF_DIRECT_INT) &&                    \
    !defined(FFF_PACKED_INT)
#ifdef FFF_LOCAL_APPLE
#define FFF_INT_KERNEL 3
#define FFF_LOCAL_INT_KERNEL
#elif defined(FFF_HAS_VECTOR) && defined(__x86_64__) && defined(__AVX2__) &&   \
    (defined(FFF_ASM) ||                                                       \
     ((defined(__tune_corei7__) || defined(__tune_skylake__)) &&               \
      !defined(FFF_EXPERIMENTAL_ASM) && !defined(FFF_PORTABLE)))
// Clang uses a bounded 128-bit window for medium signed inputs.
// GCC prefers the 16-byte path for int64 and the wider one for uint64.
#if defined(FFF_ASM) && defined(__GNUC__) && !defined(FFF_INTRINSICS)
#define FFF_INT_KERNEL 7
#elif defined(__clang__) && !defined(FFF_INTRINSICS) && defined(__GNUC__)
#define FFF_INT_KERNEL 9
#else
#define FFF_INT_KERNEL 6
#endif
#define FFF_LOCAL_INT_KERNEL
#elif FFF_LITTLE && !defined(FFF_DISABLE_SIMD) &&                              \
    ((defined(FFF_SWAR) && defined(__APPLE__) && defined(__aarch64__) &&       \
      defined(__clang__)) ||                                                   \
     (defined(__wasm__) && !defined(FFF_INTRINSICS) &&                         \
      !defined(FFF_PORTABLE)))
#define FFF_INT_KERNEL 1
#define FFF_LOCAL_INT_KERNEL
#endif
#endif
#if defined(FFF_INT_KERNEL)
#if FFF_INT_KERNEL < 0 || FFF_INT_KERNEL > 9 || !FFF_LITTLE
#error "FFF_INT_KERNEL requires 0..9 and little-endian byte order"
#elif FFF_INT_KERNEL >= 4 &&                                                   \
    (!defined(FFF_HAS_VECTOR) || !defined(__x86_64__) || !defined(__AVX2__))
#error "FFF_INT_KERNEL=4..9 require x86-64 AVX2"
#elif (FFF_INT_KERNEL == 5 || FFF_INT_KERNEL >= 7) &&                          \
    (defined(FFF_INTRINSICS) || !defined(__GNUC__))
#error "FFF_INT_KERNEL=5,7,8,9 require GNU inline assembly"
#elif (FFF_INT_KERNEL == 2 || FFF_INT_KERNEL == 3) &&                          \
    (!defined(FFF_HAS_VECTOR) || !defined(__aarch64__) ||                      \
     !defined(__ARM_FEATURE_DOTPROD))
#error "FFF_INT_KERNEL=2,3 require AArch64 NEON with dot product"
#elif FFF_INT_KERNEL == 3 && (defined(FFF_INTRINSICS) || !defined(__GNUC__))
#error "FFF_INT_KERNEL=3 requires GNU inline assembly"
#endif
#endif
#if defined(__wasm_simd128__) && defined(FFF_HAS_VECTOR) &&                    \
    !defined(FFF_INTRINSICS) && !defined(FFF_PORTABLE) &&                      \
    !defined(FFF_WASM_HYBRID)
#define FFF_LOCAL_WASM_F32
#endif
#if defined(FFF_SWAR) || defined(FFF_WASM_HYBRID) ||                           \
    defined(FFF_LOCAL_WASM_F32) || defined(FFF_LOCAL_APPLE) ||                 \
    defined(FFF_INT_KERNEL)
#include "swar.h"
#endif
#ifdef FFF_HAS_VECTOR
#if defined(__aarch64__)
#include "arm64.h"
#elif defined(__x86_64__)
#include "x86_64.h"
#endif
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
#ifdef FFF_LOCAL_INT_KERNEL
#undef FFF_INT_KERNEL
#undef FFF_LOCAL_INT_KERNEL
#endif
#ifdef FFF_LOCAL_RUN64
#undef FFF_RUN64
#undef FFF_LOCAL_RUN64
#endif
#ifdef FFF_LOCAL_OVERLAP
#undef FFF_OVERLAP
#undef FFF_LOCAL_OVERLAP
#endif
#ifdef FFF_LOCAL_APPLE
#undef FFF_LOCAL_APPLE
#undef FFF_STOPS
#undef FFF_BLOCK64
#endif
#ifdef FFF_LOCAL_FUSED
#undef FFF_LOCAL_FUSED
#undef FFF_FUSED
#endif
#ifdef FFF_LOCAL_PLANES
#undef FFF_LOCAL_PLANES
#undef FFF_PLANES
#endif
#undef FFF_COPY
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
#undef FFF_LOCAL_WASM_F32
#undef FFF_DETAIL_ASM
#ifdef FFF_LOCAL_KERNEL
#undef FFF_EXPERIMENTAL_ASM
#undef FFF_LOCAL_KERNEL
#endif
#ifdef FFF_LOCAL_SWAR
#undef FFF_SWAR
#undef FFF_LOCAL_SWAR
#endif
#endif
