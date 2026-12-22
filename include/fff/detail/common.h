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
  FFF_COPY(&v, &x, 8);
  return v;
}
FFF_INLINE uint32_t fff_bits32(float x) {
  uint32_t v;
  FFF_COPY(&v, &x, 4);
  return v;
}
typedef struct {
  uint64_t m;
  int n, point;
} fff_prefix;
FFF_CX fff_prefix fff_empty_prefix(void) {
  fff_prefix p;
  p.m = 0;
  p.n = p.point = 0;
  return p;
}

// High half of a 64-bit product, used in both directions.
FFF_CX uint64_t fff_high_product(uint64_t a, uint64_t b) {
// Wasm lowers a wide multiply to a call to compiler-rt's __multi3.
#if defined(__SIZEOF_INT128__) && !defined(FFF_PURE_C) &&                      \
    !(defined(FFF_NO_STD) && defined(__wasm__))
  return (uint64_t)(((__uint128_t)(a)*b) >> 64);
#else
  uint64_t x = a >> 32, y = b >> 32;
  uint64_t t =
      x * (uint32_t)(b) + ((uint64_t)((uint32_t)(a)) * (uint32_t)(b) >> 32);
  return x * y + (t >> 32) + ((y * (uint32_t)(a) + (uint32_t)(t)) >> 32);
#endif
}
