/* Random contents of the x87, SSE and AVX registers through XSAVE and XRSTOR: the same sums as on a real CPU? */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <setjmp.h>
#include <sys/mman.h>
#include <sys/reboot.h>
#include <sys/wait.h>
#include <immintrin.h>
typedef uint64_t u64; typedef uint8_t u8;
static u64 seed = 1;
static u64 rnd(void) { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return seed; }
static u64 sum = 0xcbf29ce484222325ull;
static void add(const void *p, size_t n) { const u8 *b = p; for (size_t i = 0; i < n; i++) sum = (sum ^ b[i]) * 0x100000001b3ull; }
static sigjmp_buf back; static volatile int trap;
static void on(int s, siginfo_t *i, void *c) { trap = s; siglongjmp(back, 1); }
/* Only what does not depend on the model: not FOP, FIP, FDP; the upper 6 bytes of the x87 registers are 0 */
static void look(const u8 *a, u64 mask)
{
    if (mask & 1) { add(a, 2); add(a + 2, 2); u8 t = a[4]; add(&t, 1); for (int i = 0; i < 8; i++) { add(a + 32 + 16 * i, 10); static const u8 z[6]; if (memcmp(a + 42 + 16 * i, z, 6)) add("bad", 3); } }
    if (mask & 6) add(a + 24, 4);
    if (mask & 2) add(a + 160, 256);
    if (mask & 4) add(a + 576, 256);
}
static int test(int argc, char **argv);
int main(int argc, char **argv)
{
    if (getpid() != 1) return test(argc, argv);
    if (!fork()) return test(argc, argv);       /* the kernel does not talk about its faults then */
    wait(0); sleep(1); reboot(RB_POWER_OFF); for (;;) pause();
}
static int test(int argc, char **argv)
{
    int guest = getppid() == 1 && argc < 2;
    struct sigaction sa = { .sa_sigaction = on, .sa_flags = SA_SIGINFO | SA_NODEFER }; sigaction(SIGSEGV, &sa, 0); sigaction(SIGFPE, &sa, 0); sigaction(SIGILL, &sa, 0); sigaction(SIGBUS, &sa, 0);
    u8 *m = mmap(0, 1 << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    int rounds = argc > 1 ? atoi(argv[1]) : 200000; if (guest) { rounds = 3000; } mprotect(m + (1 << 19), 4096, PROT_NONE);
    unsigned traps = 0, bvs = 0;
    int first = argc > 2 ? atoi(argv[2]) : 0, show = argc > 3 ? atoi(argv[3]) : guest;
    for (int r = first; r < first + rounds; r++) {
        seed = (r + 1) * 0x9e3779b97f4a7c15ull; for (int i = 0; i < 5; i++) rnd(); sum = 0xcbf29ce484222325ull;
        /* two areas; some reach into the next page */
        u8 *a = m + ((rnd() % 200) * 64) + (r % 3 ? 0 : 4096 - 512), *b = m + 65536 + ((rnd() % 200) * 64);
        u64 *q = (u64 *)a; for (int i = 0; i < 104; i++) q[i] = rnd();
        *(uint16_t *)a = 0x37f & ~(rnd() & 1 ? 0 : (rnd() & 0x3f00)); if (rnd() % 16 == 0) *(uint16_t *)a = rnd() & 0x1f7f;
        uint16_t sw = rnd(); if (rnd() % 4) sw &= 0xff00; *(uint16_t *)(a + 2) = sw;
        if (((*(uint16_t *)a ^ 0x3f) & sw & 0x3f)) *(uint16_t *)(a + 2) = sw & 0xff00;       /* no exception that waits */
        a[4] = rnd(); a[5] = 0; *(uint32_t *)(a + 24) = (rnd() & 0xffbf & ~0x1f80) | 0x1f80; if (rnd() & 1) *(uint32_t *)(a + 24) = 0x1f80 | (rnd() & 0x3f);
        for (int i = 0; i < 8; i++) memset(a + 42 + 16 * i, 0, 6);
        memset(a + 512, 0, 64); u64 bv = rnd() % 4 ? 7 : rnd() & 7; *(u64 *)(a + 512) = bv; bvs += bv == 7;
        if (rnd() % 200 == 0) *(u64 *)(a + 512) |= 1ull << (rnd() % 40 + 20); if (rnd() % 200 == 0) *(u64 *)(a + 520 + 8 * (rnd() & 1)) = 1 + rnd() % 5;
        uint32_t rf = rnd() % 4 ? 7 : rnd() & 7, sv = rnd() % 4 ? 7 : rnd() & 7; int how = rnd() % 4;
        if (rnd() % 300 == 0) *(uint32_t *)(a + 24) |= 0x10000 << (rnd() % 16);     /* reserved bits of MXCSR: a fault */
        memset(b, 0x5a, 896); memset(b + 512, 0, 64);
        u8 *pa = a, *pb = b; if (rnd() % 100 == 0) pa = m + (1 << 19) - 64 * (rnd() % 8 + 1), memcpy(pa, a, (m + (1 << 19)) - pa < 832 ? (m + (1 << 19)) - pa : 832);
        if (rnd() % 100 == 0) pa += 1 + rnd() % 63; if (rnd() % 100 == 0) pb = m + (1 << 19) - 64 * (rnd() % 8 + 1);
        /* a known state before */
        static u8 zero[1024] __attribute__((aligned(64))); *(uint32_t *)(zero + 24) = 0x1f80; *(uint16_t *)zero = 0x37f; *(u64 *)(zero + 512) = 0;
        static u8 keep[1024] __attribute__((aligned(64))); static uint32_t csr; static u8 env[32];
        trap = 0; csr = 0; int again = rnd() & 1; static u64 total; if (r == first) total = 0xcbf29ce484222325ull;
        if (!sigsetjmp(back, 1)) {
            asm volatile("xrstor64 (%0)" :: "r"(zero), "a"(7), "d"(0) : "memory");
            asm volatile("xrstor64 (%0)\n\tnop\n\tstmxcsr %3" :: "r"(pa), "a"(rf), "d"(0), "m"(csr) : "memory");
            if (how == 1) asm volatile("addps %%xmm1, %%xmm0\n\tvaddpd %%ymm2, %%ymm3, %%ymm4\n\tpxor %%xmm5, %%xmm5" ::: "memory");
            if (how == 2) asm volatile("fnstsw %%ax\n\tfincstp\n\tffree %%st(3)" ::: "ax", "memory");
            asm volatile("fnstenv %0" : "=m"(env));
            if (again) asm volatile("fldenv %0" :: "m"(env));
            asm volatile("xsave64 (%0)" :: "r"(pb), "a"(sv), "d"(0) : "memory");
        }
        if (trap) { asm volatile("xrstor64 (%0)" :: "r"(zero), "a"(7), "d"(0) : "memory"); traps++; int t = trap; add(&t, 4); goto done; }
        asm volatile("xrstor64 (%0)" :: "r"(zero), "a"(7), "d"(0) : "memory");
        /* The marks XSTATE_BV can be 0 for a part that is as after a reset: then it is not written (XSAVE writes it, though) */
        look(pb, sv & 7); add(&csr, 4); add(env, 2); add(env + 4, 2); add(env + 8, 2);
done:   total = (total ^ sum) * 0x100000001b3ull;
        if (show) { printf("r %d %016lx trap %d rf %x bv %lx sv %x how %d again %d fcw %04x fsw %04x ftw %02x csr %08x -> fcw %04x fsw %04x ftw %02x csr %08x env %04x %04x %04x csr %08x\n", r, sum, trap, rf, bv, sv, how, again, *(uint16_t *)a, *(uint16_t *)(a + 2), a[4], *(uint32_t *)(a + 24),
            *(uint16_t *)pb, *(uint16_t *)(pb + 2), pb[4], *(uint32_t *)(pb + 24), *(uint16_t *)env, *(uint16_t *)(env + 4), *(uint16_t *)(env + 8), csr); }
        if (show == 2) for (int i = 0; i < 832; i += 32) { printf("%d:", i); for (int k = 0; k < 32; k++) printf("%s%02x", k % 8 ? "" : " ", pb[i + k]); printf("\n"); }
        if (r == first + rounds - 1) sum = total;
    }
    printf("XSAVE TEST %d rounds, %u with everything, %u traps, sum %016lx\n", rounds, bvs, traps, sum); fflush(stdout);
    return 0;
}
