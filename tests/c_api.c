#include <assert.h>
#include <fff/fff_c.h>
#include <math.h>
#include <stdlib.h>

static uint64_t state = 740;
static uint64_t random_word(void) {
  state ^= state << 13;
  state ^= state >> 7;
  state ^= state << 17;
  return state;
}

static void check(const char *p, size_t n) {
  char *q;
  double expected = strtod(p, &q), v = 42;
  fff_result r = fff_from_chars_f64(p, p + n, &v);
  assert(q == p + n && r.ptr == q && !memcmp(&v, &expected, 8));
  float want = strtof(p, &q), f = 42;
  r = fff_from_chars_f32(p, p + n, &f);
  assert(q == p + n && r.ptr == q && !memcmp(&f, &want, 4));
}

int main(void) {
  char dst[21];
  memset(dst, '!', sizeof dst);
  fff_to_result w = fff_to_chars_i64(dst, dst + 19, INT64_MIN);
  assert(w.ec == EOVERFLOW && w.ptr == dst + 19 && dst[0] == '!');
  w = fff_to_chars_i64(dst, dst + 20, INT64_MIN);
  assert(!w.ec && w.ptr == dst + 20 && dst[20] == '!');
  assert(!memcmp(dst, "-9223372036854775808", 20));
  w = fff_to_chars_u64(dst, dst + 20, UINT64_MAX);
  assert(!w.ec && !memcmp(dst, "18446744073709551615", 20));
  w = fff_to_chars_u32_base(dst, dst + 8, UINT32_MAX, 16);
  assert(!w.ec && !memcmp(dst, "ffffffff", 8));
  w = fff_to_chars_i32_base(dst, dst + 8, -35, 36);
  assert(!w.ec && !memcmp(dst, "-z", 2));
  w = fff_to_chars_f64(dst, dst + 6, -0.125);
  assert(!w.ec && w.ptr == dst + 6 && !memcmp(dst, "-0.125", 6));
  w = fff_to_chars_f32(dst, dst + 2, -0.0f);
  assert(!w.ec && w.ptr == dst + 2 && !memcmp(dst, "-0", 2));
  w = fff_to_chars_f64(dst, dst + 1, 0.125);
  assert(w.ec == EOVERFLOW && w.ptr == dst + 1 && dst[0] == '-');
  char wide[28];
  memset(wide, '!', sizeof wide);
  w = fff_to_chars_f64(wide, wide + sizeof wide, 1.25);
  assert(!w.ec && w.ptr == wide + 4 && !memcmp(wide, "1.25", 4));
  for (char *q = w.ptr; q != wide + sizeof wide; ++q)
    assert(*q == '!');
  w = fff_to_chars_f32(wide, wide + sizeof wide, 1.25f);
  assert(!w.ec && w.ptr == wide + 4 && !memcmp(wide, "1.25", 4));
  for (char *q = w.ptr; q != wide + sizeof wide; ++q)
    assert(*q == '!');
  w = fff_to_chars_f64(wide, wide + 27, -1.2345678901234568e-250);
  assert(!w.ec && w.ptr == wide + 24 && wide[27] == '!');
  assert(!memcmp(wide, "-1.2345678901234568e-250", 24));
  wide[19] = '!';
  w = fff_to_chars_f32(wide, wide + 19, 123456792.0f);
  assert(!w.ec && w.ptr == wide + 9 && wide[19] == '!');
  assert(!memcmp(wide, "123456792", 9));
  // Only the returned prefix is live when appending with overwrite.
  char stream[64];
  char *end = stream + sizeof stream;
  w = fff_to_chars_overwrite_f64(stream, end, 1.25);
  assert(!w.ec && w.ptr == stream + 4);
  *w.ptr = ',';
  w = fff_to_chars_overwrite_f32(w.ptr + 1, end, -0.5f);
  assert(!w.ec && w.ptr == stream + 9 && !memcmp(stream, "1.25,-0.5", 9));
  w = fff_to_chars_overwrite_i32(stream, end, -2147483647);
  assert(!w.ec && w.ptr == stream + 11 && !memcmp(stream, "-2147483647", 11));
  w = fff_to_chars_overwrite_u32(stream, end, UINT32_MAX);
  assert(!w.ec && w.ptr == stream + 10 && !memcmp(stream, "4294967295", 10));
  w = fff_to_chars_overwrite_i64(stream, end, INT64_MIN);
  assert(!w.ec && w.ptr == stream + 20 &&
         !memcmp(stream, "-9223372036854775808", 20));
  w = fff_to_chars_overwrite_u64(stream, end, UINT64_MAX);
  assert(!w.ec && w.ptr == stream + 20 &&
         !memcmp(stream, "18446744073709551615", 20));
  w = fff_to_chars_overwrite_u64_base(stream, end, 255, 16);
  assert(!w.ec && w.ptr == stream + 2 && !memcmp(stream, "ff", 2));
  memset(stream, '!', sizeof stream);
  w = fff_to_chars_overwrite_i32_base(stream, end, 42, 1);
  assert(w.ec == EINVAL && w.ptr == stream);
  w = fff_to_chars_overwrite_f64(stream, stream + 3, 1.25);
  assert(w.ec == EOVERFLOW && w.ptr == stream + 3);
  for (char *q = stream; q != end; ++q)
    assert(*q == '!');
  const char *p = "-9223372036854775808!";
  int64_t i = 0;
  fff_result r = fff_from_chars_i64(p, p + 21, &i);
  assert(!r.ec && r.ptr == p + 20 && i == INT64_MIN);
  p = "18446744073709551615";
  uint64_t u = 0;
  r = fff_from_chars_u64(p, p + 20, &u);
  assert(!r.ec && r.ptr == p + 20 && u == UINT64_MAX);
  p = "18446744073709551616";
  r = fff_from_chars_u64(p, p + 20, &u);
  assert(r.ec == ERANGE && r.ptr == p + 20 && u == UINT64_MAX);
  p = "-80000000";
  int32_t j = 0;
  r = fff_from_chars_i32_base(p, p + 9, &j, 16);
  assert(!r.ec && j == INT32_MIN && r.ptr == p + 9);
  uint32_t k = 17;
  r = fff_from_chars_u32(p, p + 9, &k);
  assert(r.ec == EINVAL && k == 17 && r.ptr == p);
  p = "-1e-999";
  double v = 42;
  r = fff_from_chars_f64(p, p + 7, &v);
  assert(r.ec == ERANGE && r.ptr == p + 7 && v == 0 && signbit(v));
  p = "1e999";
  float f = 42;
  r = fff_from_chars_f32(p, p + 5, &f);
  assert(r.ec == ERANGE && r.ptr == p + 5 && isinf(f));
  p = "1e+";
  r = fff_from_chars_f64(p, p + 3, &v);
  assert(!r.ec && v == 1 && r.ptr == p + 1);
  p = ".";
  r = fff_from_chars_f64(p, p + 1, &v);
  assert(r.ec == EINVAL && r.ptr == p && v == 1);
  p = "1.00000000000000011102230246251565404236316680908203125";
  check(p, strlen(p));
  for (unsigned trial = 0; trial < 100000; ++trial) {
    char s[2200];
    size_t n = 0;
    if (random_word() & 1)
      s[n++] = '-';
    unsigned digits = 1 + random_word() % (trial % 16 ? 24 : 2048);
    unsigned dot = random_word() % (digits + 1);
    for (unsigned a = 0; a < digits; a++) {
      if (a == dot)
        s[n++] = '.';
      s[n++] = (char)('0' + random_word() % 10);
    }
    if (random_word() & 1) {
      s[n++] = 'e';
      s[n++] = (random_word() & 1) ? '+' : '-';
      for (int a = 0; a < 3; a++)
        s[n++] = (char)('0' + random_word() % 10);
    }
    s[n] = 0;
    check(s, n);
  }
  // Exercise every possible first non-digit position in the 64-byte loop.
  char buf[260];
  memset(buf, '5', sizeof buf);
  buf[1] = '.';
  for (int a = 21; a < 260; a++) {
    buf[a] = (char)0xff;
    r = fff_from_chars_f64(buf, buf + sizeof buf, &v);
    assert(!r.ec && r.ptr == buf + a);
    buf[a] = '5';
  }
}
