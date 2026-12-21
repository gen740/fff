// Included in fff::detail after lut. GNU extended asm, default assembler
// dialect. The only successful exit stores the result and returns p+n. All
// other paths return null, leaving the caller's destination untouched.
#if FFF_FULL_ASM < 1 || FFF_FULL_ASM > 3
#error "Choose FFF_FULL_ASM=1, 2 or 3"
#endif
[[gnu::always_inline]] inline const char *whole(const char *p, const char *end,
                                                double &out) noexcept {
  const char *next;
#if FFF_FULL_ASM == 3
  double result;
#endif
#if defined(__x86_64__) && defined(__AVX2__) && defined(__BMI__)
#if FFF_FULL_ASM != 3
  unsigned csr;
#endif
  asm("cmpq $4,%[len]\n"
      "jb 9f\n"
#if FFF_FULL_ASM == 1
      "stmxcsr %[csr]\n"
      "cmpq $16,%[len]\n"
      "jb 1f\n"
      "vmovdqu (%[p]),%%xmm0\n"
      "jmp 3f\n"
#else
      // Move the infrequent partial-load path out of line for streams.
      "cmpq $16,%[len]\n"
      "jb 7f\n"
      "vmovdqu (%[p]),%%xmm0\n"
#endif
      "3:\n"
      "vpaddb %[bias],%%xmm0,%%xmm1\n"
      "xorl %%r8d,%%r8d\n"
      "cmpb $45,(%[p])\n"
      "sete %%r8b\n"
      "vpcmpgtb %[limit],%%xmm1,%%xmm1\n"
      "vpsubb %[ascii],%%xmm0,%%xmm0\n"
      "vpmovmskb %%xmm1,%%eax\n"
      "orl $65536,%%eax\n"
      "andn %%eax,%%r8d,%%eax\n"
      "tzcnt %%eax,%%ecx\n"
#if FFF_FULL_ASM >= 2
      "blsr %%eax,%%edx\n"
      "tzcnt %%edx,%%edx\n"
#if FFF_FULL_ASM == 3
      // Like fast_float, test whether 1+tiny and 1-tiny round equally.
      "vaddss %[tiny],%[one],%%xmm2\n"
      "vsubss %[tiny],%[one],%%xmm1\n"
#else
      "stmxcsr %[csr]\n"
#endif
#endif
      // ecx = first non-digit, edx = token length, r9 = fraction length
      "cmpl %%r8d,%%ecx\n"
      "jbe 9f\n"
      "cmpl $16,%%ecx\n"
      "je 9f\n"
      "xorl %%r9d,%%r9d\n"
      "cmpq %[len],%%rcx\n"
      "je 4f\n"
      "cmpb $46,(%[p],%%rcx)\n"
      "jne 4f\n"
#if FFF_FULL_ASM == 1
      "blsr %%eax,%%edx\n"
      "tzcnt %%edx,%%edx\n"
#endif
      "cmpl $16,%%edx\n"
      "je 9f\n"
      "leal -1(%%rdx),%%r9d\n"
      "subl %%ecx,%%r9d\n"
      "jmp 5f\n"
      "4: movl %%ecx,%%edx\n"
      "5: cmpq %[len],%%rdx\n"
      "je 6f\n"
      "movzbl (%[p],%%rdx),%%eax\n"
      "orl $32,%%eax\n"
      "cmpl $101,%%eax\n"
      "je 9f\n"
      "6: leaq (%[p],%%rdx),%[next]\n"
      "shll $4,%%edx\n"
      "addl %%ecx,%%edx\n"
      "movl %%r8d,%%eax\n"
      "shll $8,%%eax\n"
      "addl %%eax,%%edx\n"
      "shll $4,%%edx\n"
      "vpshufb (%[lut],%%rdx),%%xmm0,%%xmm0\n"
      "vpmaddubsw %[ten],%%xmm0,%%xmm0\n"
      "vpmaddwd %[hundred],%%xmm0,%%xmm0\n"
      "vpackssdw %%xmm0,%%xmm0,%%xmm0\n"
      "vpmaddwd %[large],%%xmm0,%%xmm0\n"
#if FFF_FULL_ASM == 3
      "vucomiss %%xmm1,%%xmm2\n"
#else
      "testl $24576,%[csr]\n"
#endif
      "jnz 9f\n"
      "shlq $63,%%r8\n"
      "vmovq %%r8,%%xmm2\n"
#if FFF_FULL_ASM == 1
      "vmovd %%xmm0,%%eax\n"
      "vpextrd $1,%%xmm0,%%ecx\n"
#else
      "vmovq %%xmm0,%%rcx\n"
      "movl %%ecx,%%eax\n"
      "shrq $32,%%rcx\n"
#endif
      "imulq $100000000,%%rax,%%rax\n"
      "addq %%rcx,%%rax\n"
      "vcvtsi2sdq %%rax,%%xmm2,%%xmm0\n"
      "vxorpd %%xmm2,%%xmm0,%%xmm0\n"
#if FFF_FULL_ASM == 3
      "vdivsd %c[scale](%[lut],%%r9,8),%%xmm0,%[value]\n"
#else
      "vdivsd %c[scale](%[lut],%%r9,8),%%xmm0,%%xmm0\n"
      "vmovsd %%xmm0,(%[out])\n"
#endif
      "jmp 0f\n"
#if FFF_FULL_ASM >= 2
      "7:\n"
#endif
      "1: cmpq $8,%[len]\n"
      "jb 2f\n"
      "vmovq (%[p]),%%xmm0\n"
      "vpinsrq $1,-8(%[p],%[len]),%%xmm0,%%xmm0\n"
      "jmp 8f\n"
      "2: vmovd (%[p]),%%xmm0\n"
      "vpinsrd $1,-4(%[p],%[len]),%%xmm0,%%xmm0\n"
      "8: movq %[len],%%rax\n"
      "shlq $4,%%rax\n"
      "vpshufb %c[splice](%[lut],%%rax),%%xmm0,%%xmm0\n"
      "jmp 3b\n"
      "9: xorl %k[next],%k[next]\n"
      "0:"
#if FFF_FULL_ASM == 3
      : [next] "=&r"(next), [value] "=&x"(result)
      : [one] "x"(1.f), [tiny] "x"(0x1p-126f),
#else
      : [next] "=&r"(next), [csr] "=m"(csr)
      : [out] "r"(&out),
#endif
        [p] "r"(p), [len] "r"(end - p), [lut] "r"(&lut),
        [scale] "i"(__builtin_offsetof(tables, scale)),
        [splice] "i"(__builtin_offsetof(tables, splice)),
        [bias] "x"(_mm_set1_epi8(80)), [limit] "x"(_mm_set1_epi8(-119)),
        [ascii] "x"(_mm_set1_epi8(48)), [ten] "x"(_mm_set1_epi16(0x010a)),
        [hundred] "x"(_mm_set1_epi32(0x00010064)),
        [large] "x"(_mm_set1_epi32(0x00012710))
      : "rax", "rcx", "rdx", "r8", "r9", "xmm0", "xmm1", "xmm2", "cc",
        "memory");
#elif defined(__aarch64__) && defined(__ARM_FEATURE_DOTPROD)
  const uint32x4_t weights = {10000, 1, 10000, 1};
  asm("cmp %[len],#4\n"
      "b.lo 9f\n"
      "cmp %[len],#16\n"
      "b.lo 7f\n"
      "ldr q0,[%[p]]\n"
      "3: ldrb w9,[%[p]]\n"
      "sub v0.16b,v0.16b,%[ascii].16b\n"
      "cmp w9,#45\n"
      "cset w9,eq\n"
      "cmhi v1.16b,v0.16b,%[limit].16b\n"
      "shrn v1.8b,v1.8h,#4\n"
      "fmov x10,d1\n"
      "and x10,x10,#0x1111111111111111\n"
      "bic x10,x10,x9\n"
      "rbit x11,x10\n"
      "clz x11,x11\n"
#if FFF_FULL_ASM >= 2
      "sub x12,x10,#1\n"
      "and x12,x12,x10\n"
      "rbit x12,x12\n"
      "clz x12,x12\n"
      "lsr x12,x12,#2\n"
      "mrs x15,fpcr\n"
#endif
      "lsr x11,x11,#2\n"
      "cmp x11,x9\n"
      "b.ls 9f\n"
      "cmp x11,#16\n"
      "b.eq 9f\n"
      "mov x13,#0\n"
      "cmp x11,%[len]\n"
      "b.eq 4f\n"
      "ldrb w14,[%[p],x11]\n"
      "cmp w14,#46\n"
      "b.ne 4f\n"
#if FFF_FULL_ASM == 1
      "sub x12,x10,#1\n"
      "and x12,x12,x10\n"
      "rbit x12,x12\n"
      "clz x12,x12\n"
      "lsr x12,x12,#2\n"
#endif
      "cmp x12,#16\n"
      "b.eq 9f\n"
      "sub x13,x12,x11\n"
      "sub x13,x13,#1\n"
      "b 5f\n"
      "4: mov x12,x11\n"
      "5: cmp x12,%[len]\n"
      "b.eq 6f\n"
      "ldrb w14,[%[p],x12]\n"
      "orr w14,w14,#32\n"
      "cmp w14,#101\n"
      "b.eq 9f\n"
      "6: add %[next],%[p],x12\n"
      "sub x11,x11,x9\n"
      "sub x12,x12,x9\n"
      "add x11,x11,x12,lsl #4\n"
      "add x11,%[lut],x11,lsl #4\n"
      "ldr q1,[x11]\n"
      "dup v2.16b,w9\n"
      "add v1.16b,v1.16b,v2.16b\n"
      "tbl v0.16b,{v0.16b},v1.16b\n"
      "movi v1.4s,#0\n"
      "mul v0.16b,v0.16b,%[ten].16b\n"
      "udot v1.4s,v0.16b,%[hundred].16b\n"
      "mul v1.4s,v1.4s,%[large].4s\n"
      "uaddlp v1.2d,v1.4s\n"
#if FFF_FULL_ASM == 1
      "mrs x15,fpcr\n"
#endif
      "tst x15,#0xc00000\n"
      "b.ne 9f\n"
      "ldr d2,[%[scale],x13,lsl #3]\n"
      "fmov x10,d1\n"
      "umov x14,v1.d[1]\n"
      "madd x14,x10,%[base],x14\n"
      "ucvtf d0,x14\n"
#if FFF_FULL_ASM == 1
      "fdiv d0,d0,d2\n"
      "cbz x9,1f\n"
      "fneg d0,d0\n"
      "1: str d0,[%[out]]\n"
#else
      "fneg d1,d0\n"
      "cmp x9,#0\n"
      "fcsel d1,d0,d1,eq\n"
#if FFF_FULL_ASM == 3
      "fdiv %d[value],d1,d2\n"
#else
      "fdiv d1,d1,d2\n"
      "str d1,[%[out]]\n"
#endif
#endif
      "b 0f\n"
      "7: add x11,%[p],%[len]\n"
      "cmp %[len],#8\n"
      "b.lo 2f\n"
      "ldr d0,[%[p]]\n"
      "ldur d1,[x11,#-8]\n"
      "ins v0.d[1],v1.d[0]\n"
      "b 8f\n"
      "2: ldr s0,[%[p]]\n"
      "ldur s1,[x11,#-4]\n"
      "ins v0.s[1],v1.s[0]\n"
      "8: add x11,%[splice],%[len],lsl #4\n"
      "ldr q1,[x11]\n"
      "tbl v0.16b,{v0.16b},v1.16b\n"
      "b 3b\n"
      "9: mov %[next],xzr\n"
      "0:"
#if FFF_FULL_ASM == 3
      : [next] "=&r"(next), [value] "=&w"(result)
      : [p] "r"(p), [len] "r"(end - p), [lut] "r"(&lut),
#else
      : [next] "=&r"(next)
      : [p] "r"(p), [len] "r"(end - p), [out] "r"(&out), [lut] "r"(&lut),
#endif
        [scale] "r"(lut.scale), [splice] "r"(lut.splice),
        [base] "r"(uint64_t(100000000)), [ascii] "w"(vdupq_n_u8(48)),
        [limit] "w"(vdupq_n_u8(9)), [ten] "w"(vdupq_n_u16(0x010a)),
        [hundred] "w"(vdupq_n_u32(0x01016464)), [large] "w"(weights)
      : "x9", "x10", "x11", "x12", "x13", "x14", "x15", "v0", "v1", "v2", "cc",
        "memory");
#else
#error "Full ASM requires AArch64 dot product or x86-64 AVX2 and BMI1"
#endif
#if FFF_FULL_ASM == 3
  if (next)
    out = result;
#endif
  return next;
}
