// Compiler and target selection shared by the C and C++ entry points.

#if defined(__GNUC__)
#define FFF_FORCE __attribute__((always_inline))
#define FFF_COLD __attribute__((noinline))
#else
#define FFF_FORCE
#define FFF_COLD
#endif

#ifdef __cplusplus
#include "cpp/traits.h"
#define FFF_DATA inline constexpr
#define FFF_INLINE inline
#define FFF_CX constexpr
#define FFF_COLD_FN FFF_COLD constexpr
#define FFF_CONSTANT() fff_detail::is_constant_evaluated()
#define FFF_IF if constexpr
#define FFF_TEMPLATE template <class Char>
#define FFF_CHAR Char
#define FFF_NARROW (fff_detail::is_same_v<Char, char>)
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
#define FFF_INTEL_CLANG_AVX2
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

// Formatting kernels. Load the selected tables only on little-endian targets.
#if defined(FFF_HAS_VECTOR) &&                                                 \
    (defined(__aarch64__) || defined(__wasm_simd128__) ||                      \
     (defined(__x86_64__) && defined(__SSSE3__)))
#define FFF_VECTOR_DIGITS
#endif
#if defined(FFF_VECTOR_DIGITS) && defined(__aarch64__) &&                      \
    defined(__APPLE__) && defined(__clang__) && !defined(FFF_INTRINSICS) &&    \
    !defined(FFF_PORTABLE)
#define FFF_APPLE_DIGITS
#endif
#if defined(__x86_64__) && defined(__GNUC__) && !defined(FFF_PURE_C) &&        \
    !defined(FFF_INTRINSICS) && !defined(FFF_DISABLE_SIMD) &&                  \
    !defined(FFF_SWAR) && !defined(FFF_PORTABLE)
#define FFF_WRITE_CMOV
#endif

// On Apple Silicon save general registers in the cold callees of
// an inlined loop. Restrict the calling convention to internal helpers.
#if defined(__clang__) && defined(__aarch64__) && defined(__APPLE__) &&        \
    defined(FFF_HAS_VECTOR)
#define FFF_WRITER_SAVE __attribute__((preserve_most))
#else
#define FFF_WRITER_SAVE
#endif
#if defined(__GNUC__) && !defined(FFF_NO_BUILTINS)
#define FFF_WRITE_RARE(c) __builtin_expect((c), 0)
#else
#define FFF_WRITE_RARE(c) (c)
#endif
