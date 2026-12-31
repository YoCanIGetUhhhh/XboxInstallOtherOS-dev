#!/usr/bin/env python3
"""areas.py <qemu-src> (after lists.py): the registers of a thread are saved and loaded in one go.

At each change of threads the system saves the x87, SSE and AVX registers of one thread (XSAVE) and loads those of the other one
(XRSTOR).  QEMU moves the x87 part in 50 small steps with a check of the address for each one, and asks the page tables twice.
In a game under Wine each question to its server means two changes of threads.

1. The usual case - all three parts, one piece of memory - is a copy of 832 bytes.
2. XRSTOR ended the block and went back to the main loop.  Now it looks for the next block itself.
3. The CPU has no MPX any more: no current system uses it, current CPUs do not have it, and its registers made the area larger.
4. As a real CPU does it (compared with one, random states): MXCSR is saved and loaded with AVX alone, too, and a value with bits that
   do not exist is an error.  x87: FNSTENV masks all exceptions, bit 6 of the control word is always 1, and the marks for "an
   exception waits" follow from the exceptions that are not masked, whatever was loaded.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("areas.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("areas: %s OK" % path)


sub("target/i386/tcg/fpu_helper.c", [("""static void do_xsave_access(X86Access *ac, target_ulong ptr, uint64_t rfbm,
                            uint64_t inuse, uint64_t opt)
{
    uint64_t old_bv, new_bv;

    if (opt & XSTATE_FP_MASK) {
        do_xsave_fpu(ac, ptr);
    }
    if (rfbm & XSTATE_SSE_MASK) {
""", """/* The three parts that a change of threads is about: together 832 bytes */
#define XSAVE_QUICK (XSTATE_FP_MASK | XSTATE_SSE_MASK | XSTATE_YMM_MASK)
#define XSAVE_QUICK_SIZE (XO(avx_state) + sizeof(XSaveAVX))

#ifdef __x86_64__
#include <immintrin.h>

static void xsave_quick(CPUX86State *env, uint8_t *p)
{
    __m128i tags = _mm_loadl_epi64((const __m128i *)env->fptags);
    unsigned empty = _mm_movemask_epi8(_mm_slli_epi64(tags, 7)) & 0xff;
    unsigned fpus = (env->fpus & ~0x3800) | (env->fpstt & 0x7) << 11;

    stq_le_p(p, env->fpuc | (uint64_t)(fpus & 0xffff) << 16 | (uint64_t)(empty ^ 0xff) << 32);
    stq_le_p(p + XO(legacy.fpip), 0);
    stq_le_p(p + XO(legacy.fpdp), 0);
    update_mxcsr_from_sse_status(env);
    stq_le_p(p + XO(legacy.mxcsr), env->mxcsr | 0xffffull << 32);
    for (int i = 0; i < 8; i++) {
        const floatx80 *r = &ST(i);

        _mm_storeu_si128((__m128i *)(p + XO(legacy.fpregs) + i * 16), _mm_set_epi64x(r->high, r->low));
    }
    xmm_to_area(env, (char *)p + XO(legacy.xmm_regs), 16, 0);
    xmm_to_area(env, (char *)p + XO(avx_state), 16, 1);
}

static void xrstor_quick(CPUX86State *env, const uint8_t *p)
{
    const __m128i bits = _mm_set_epi8(0, 0, 0, 0, 0, 0, 0, 0, -128, 64, 32, 16, 8, 4, 2, 1);
    __m128i used = _mm_and_si128(_mm_set1_epi8(p[4]), bits);
    uint16_t fpuc = lduw_le_p(p);

    if (env->fpuc != fpuc) {
        cpu_set_fpuc(env, fpuc);
    }
    cpu_set_fpus(env, lduw_le_p(p + 2));
    /* 0: in use, 1: empty */
    _mm_storel_epi64((__m128i *)env->fptags, _mm_and_si128(_mm_cmpeq_epi8(used, _mm_setzero_si128()), _mm_set1_epi8(1)));
    for (int i = 0; i < 8; i++) {
        floatx80 *r = &ST(i);

        r->low = ldq_le_p(p + XO(legacy.fpregs) + i * 16);
        r->high = lduw_le_p(p + XO(legacy.fpregs) + i * 16 + 8);
    }
    cpu_set_mxcsr(env, ldl_le_p(p + XO(legacy.mxcsr)));
    for (int i = 0; i < 16; i++) {
        __m128i a = _mm_loadu_si128((const __m128i *)(p + XO(legacy.xmm_regs) + i * 16));
        __m128i b = _mm_loadu_si128((const __m128i *)(p + XO(avx_state) + i * 16));

#ifdef __AVX2__
        _mm256_storeu_si256((__m256i *)&env->xmm_regs[i], _mm256_inserti128_si256(_mm256_castsi128_si256(a), b, 1));
#else
        _mm_storeu_si128((__m128i *)&env->xmm_regs[i].ZMM_Q(0), a);
        _mm_storeu_si128((__m128i *)&env->xmm_regs[i].ZMM_Q(2), b);
#endif
    }
}
#else
static void xsave_quick(CPUX86State *env, uint8_t *p) { g_assert_not_reached(); }
static void xrstor_quick(CPUX86State *env, const uint8_t *p) { g_assert_not_reached(); }
#endif

static void do_xsave_access(X86Access *ac, target_ulong ptr, uint64_t rfbm,
                            uint64_t inuse, uint64_t opt)
{
    uint64_t old_bv, new_bv;

#ifdef __x86_64__
    if ((opt & XSAVE_QUICK) == XSAVE_QUICK && (ac->env->hflags & HF_CS64_MASK)) {
        uint8_t *p = access_direct(ac, ptr, XSAVE_QUICK_SIZE);

        if (likely(p)) {
            xsave_quick(ac->env, p);
            if (likely(rfbm == XSAVE_QUICK)) {
                p += XO(header.xstate_bv);
                stq_le_p(p, (ldq_le_p(p) & ~rfbm) | (inuse & rfbm));
                return;
            }
            opt &= ~XSAVE_QUICK;
        }
    }
#endif
    if (opt & XSTATE_FP_MASK) {
        do_xsave_fpu(ac, ptr);
    }
    if (rfbm & (XSTATE_SSE_MASK | XSTATE_YMM_MASK)) {
"""), ("""    /* Never save anything not enabled by XCR0.  */
    rfbm &= env->xcr0;
    opt &= rfbm;
""", """    /* Never save anything not enabled by XCR0.  */
    rfbm &= env->xcr0;
    opt &= rfbm;
#if defined(__x86_64__) && !defined(CONFIG_USER_ONLY)
    if (likely(rfbm == XSAVE_QUICK && opt == XSAVE_QUICK && (env->hflags & HF_CS64_MASK) &&
               (ptr & ~TARGET_PAGE_MASK) <= TARGET_PAGE_SIZE - XSAVE_QUICK_SIZE)) {
        uint8_t *p = probe_access(env, ptr, XSAVE_QUICK_SIZE, MMU_DATA_STORE, cpu_mmu_index(env_cpu(env), false), ra);

        if (likely(p)) {
            xsave_quick(env, p);
            p += XO(header.xstate_bv);
            stq_le_p(p, (ldq_le_p(p) & ~rfbm) | (inuse & rfbm));
            return;
        }
    }
#endif
"""), ("""#undef XO

void helper_xrstor(CPUX86State *env, target_ulong ptr, uint64_t rfbm)
{
    uintptr_t ra = GETPC();
    X86Access ac;
    uint64_t xstate_bv;
    unsigned size, size_ext;

    host_mxcsr_get_flags(env);
    do_xsave_chk(env, ptr, ra);
""", """void helper_xrstor(CPUX86State *env, target_ulong ptr, uint64_t rfbm)
{
    uintptr_t ra = GETPC();
    X86Access ac;
    uint64_t xstate_bv;
    unsigned size, size_ext;

    do_xsave_chk(env, ptr, ra);
#if defined(__x86_64__) && !defined(CONFIG_USER_ONLY)
    if (likely((rfbm & env->xcr0) == XSAVE_QUICK && (env->hflags & HF_CS64_MASK) &&
               (ptr & ~TARGET_PAGE_MASK) <= TARGET_PAGE_SIZE - XSAVE_QUICK_SIZE)) {
        void *p;

        if (likely(!probe_access_flags(env, ptr, XSAVE_QUICK_SIZE, MMU_DATA_LOAD, cpu_mmu_index(env_cpu(env), false),
                                       true, &p, ra)) &&
            likely(ldq_le_p(p + XO(header.xstate_bv)) == XSAVE_QUICK &&
                   !(ldq_le_p(p + XO(header.xcomp_bv)) | ldq_le_p(p + XO(header.reserve0))) &&
                   !lduw_le_p(p + XO(legacy.mxcsr) + 2))) {
            xrstor_quick(env, p);
            host_mxcsr_load(env);
            return;
        }
    }
#endif
    host_mxcsr_get_flags(env);
"""), ("""    rfbm &= env->xcr0;
    size_ext = xsave_area_size(rfbm & xstate_bv, false);
""", """    rfbm &= env->xcr0;
    if ((rfbm & (XSTATE_SSE_MASK | XSTATE_YMM_MASK)) && access_ldw(&ac, ptr + XO(legacy.mxcsr) + 2)) {
        raise_exception_ra(env, EXCP0D_GPF, ra);
    }
#undef XO
    size_ext = xsave_area_size(rfbm & xstate_bv, false);
"""), ("""    if (rfbm & XSTATE_SSE_MASK) {
        /* Note that the standard form of XRSTOR loads MXCSR from memory
           whether or not the XSTATE_BV bit is set.  */
        do_xrstor_mxcsr(ac, ptr);
        if (xstate_bv""", """    if (rfbm & (XSTATE_SSE_MASK | XSTATE_YMM_MASK)) {
        /* Note that the standard form of XRSTOR loads MXCSR from memory
           whether or not the XSTATE_BV bit is set.  */
        do_xrstor_mxcsr(ac, ptr);
    }
    if (rfbm & XSTATE_SSE_MASK) {
        if (xstate_bv""")])

sub("target/i386/tcg/fpu_helper.c", [("""    do_fstenv(&ac, ptr, data32);
}
""", """    do_fstenv(&ac, ptr, data32);
    if ((env->fpuc & 0x3f) != 0x3f) {
        cpu_set_fpuc(env, env->fpuc | 0x3f);
    }
}
"""), ("""    env->fpus = fpus & ~0x3800 & ~FPUS_B;
    env->fpus |= env->fpus & FPUS_SE ? FPUS_B : 0;
""", """    env->fpus = fpus & ~0x3800 & ~(FPUS_B | FPUS_SE);
    env->fpus |= fpus & ~env->fpuc & FPUC_EM ? FPUS_B | FPUS_SE : 0;
""")])

sub("target/i386/tcg/fpu_helper.c", [("""    env->fpstt = (env->fpstt - 1) & 7;
    env->fpus &= ~0x4700;
""", """    env->fpstt = (env->fpstt - 1) & 7;
    env->fpus &= ~0x0200;
"""), ("""    env->fpstt = (env->fpstt + 1) & 7;
    env->fpus &= ~0x4700;
""", """    env->fpstt = (env->fpstt + 1) & 7;
    env->fpus &= ~0x0200;
""")])

sub("target/i386/cpu.h", [("""static inline void cpu_set_fpuc(CPUX86State *env, uint16_t fpuc)
{
     env->fpuc = fpuc;
""", """static inline void cpu_set_fpuc(CPUX86State *env, uint16_t fpuc)
{
     env->fpuc = (fpuc & 0x1f3f) | 0x40;
""")])

sub("target/i386/cpu.c", [("CPUID_7_0_EBX_CLWB | CPUID_7_0_EBX_MPX | CPUID_7_0_EBX_FSGSBASE | \\\n", "CPUID_7_0_EBX_CLWB | CPUID_7_0_EBX_FSGSBASE | \\\n")])

sub("target/i386/tcg/emit.c.inc", [("""    gen_helper_xrstor(tcg_env, s->A0, features);
    s->base.is_jmp = DISAS_EOB_NEXT;
    if (s->cpuid_7_0_ebx_features & CPUID_7_0_EBX_MPX) {
        /*
         * XRSTOR is how MPX is enabled, which changes how
         * we translate.  Thus we need to end the TB.
         */
        s->base.is_jmp = DISAS_EOB_NEXT;
    }
""", """    gen_helper_xrstor(tcg_env, s->A0, features);
    /* The flags of the next block can be others: MPX, x87 with exceptions.  Look for it. */
    gen_update_cc_op(s);
    gen_update_eip_next(s);
    s->base.is_jmp = DISAS_JUMP;
""")])
