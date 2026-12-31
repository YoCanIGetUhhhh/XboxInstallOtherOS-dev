/* ft.c : pages of programs in Linux come and go, change their rights, move, are shared with a child until somebody writes.  Everything that is read,
   written and run is compared with what it should be.  For native/tcg/far.py: with UWP_TLB_BITS=6 nearly all pages are in use without an entry in the
   TLB.  gcc -O2 -static -pthread [-m32]; as /init or as a program: ft SECONDS PROCESSES SEED */
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/reboot.h>
#include <sys/wait.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#define N 3000
#define PG 4096
#define THREADS 2
typedef struct { volatile uint32_t tag, own[7]; uint8_t code[THREADS + 1][16]; } page;
static char *base; static uint32_t tag[N]; static uint8_t prot[N]; static volatile uint32_t seq[N]; static volatile int stop, wrong_n, busy[THREADS + 1]; static unsigned long done[12]; static int nr;
static __thread sigjmp_buf back; static __thread volatile int guard; static __thread uint64_t seed; static __thread int me;
static uint32_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return seed >> 16; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static page *at(int i) { return (page *)(base + (size_t)i * PG); }
static void other(int s, siginfo_t *i, void *u);
static void segv(int s, siginfo_t *i, void *u) { if (!guard) other(s, i, u); siglongjmp(back, 1); }
/* A signal that nobody expects: where, and which code */
static void other(int s, siginfo_t *i, void *u)
{
    ucontext_t *c = u; uint8_t *a = (uint8_t *)i->si_addr;
#ifdef __x86_64__
    unsigned long pc = c->uc_mcontext.gregs[REG_RIP], sp = c->uc_mcontext.gregs[REG_RSP];
#else
    unsigned long pc = c->uc_mcontext.gregs[REG_EIP], sp = c->uc_mcontext.gregs[REG_ESP];
#endif
    char m[400]; int l = snprintf(m, sizeof m, "FAR TEST FAIL: signal %d code %d in process %d thread %d (guard %d), address %p, at %lx, stack %lx:", s, i->si_code, nr, me, guard, a, pc, sp);
    if (s != SIGSEGV && s != SIGBUS) for (int k = -8; k < 16; k++) l += snprintf(m + l, sizeof m - l, " %02x", ((uint8_t *)pc)[k]); m[l++] = '\n'; (void)!write(1, m, l); _exit(4);
}
static void wrong(const char *w, int i, uint32_t a, uint32_t b) { if (__sync_fetch_and_add(&wrong_n, 1) < 6) printf("WRONG process %d thread %d: %s, page %d: %x instead of %x (rights %d)\n", nr, me, w, i, a, b, prot[i]); }
static int rd(volatile uint32_t *p, uint32_t *v) { guard = 1; if (sigsetjmp(back, 0)) { guard = 0; return 1; } *v = *p; guard = 0; return 0; }
static int wr(volatile uint32_t *p, uint32_t v) { guard = 1; if (sigsetjmp(back, 0)) { guard = 0; return 1; } *p = v; guard = 0; return 0; }
static int run(void *p, uint32_t *v) { guard = 1; if (sigsetjmp(back, 0)) { guard = 0; return 1; } *v = ((uint32_t (*)(void))p)(); guard = 0; return 0; }
static char *many; static volatile uint32_t sink;
static void scan(void) { int n = rnd() % 700, k = rnd() % 2000; for (int i = 0; i < n; i++) sink += *(volatile uint32_t *)(many + (size_t)((k + i) % 2000) * PG); }
/* One look at a page: @who may write to its own words */
static void look(int i)
{
    uint32_t s = seq[i], t, v = 0, x; int p, r; __sync_synchronize(); if (s & 1) return; t = tag[i]; p = prot[i]; __sync_synchronize();
#define SAME (__sync_synchronize(), seq[i] == s)
    r = rd(&at(i)->tag, &v); if (!SAME) return; if (r || v != t) wrong("read", i, r ? 0xdead : v, t);
    if (rnd() & 1) { x = rnd(); r = wr(&at(i)->own[me], x); v = 0; if (!r) rd(&at(i)->own[me], &v); if (!SAME) return; if (r != !(p & 2)) wrong("write, fault", i, r, !(p & 2)); else if (!r && v != x) wrong("write", i, v, x); }
    if (!(rnd() & 3) && (p & 2)) for (int k = 0; k < 2; k++) {      /* a function that is changed */
        uint8_t *c = at(i)->code[me]; x = rnd(); r = wr((volatile uint32_t *)c, 0x000000b8 | x << 8) | wr((volatile uint32_t *)(c + 4), x >> 24 | 0xc300); if (!SAME) return; if (r) { wrong("function, fault", i, r, 0); return; }
        if (rnd() & 1) scan();
        busy[me] = i + 1; if (!SAME) { busy[me] = 0; return; } r = run(c, &v); busy[me] = 0; if (!SAME) return; if (r || v != x) wrong("function", i, r ? 0xdead : v, x);
    }
    __sync_fetch_and_add(&done[0], 1);
}
static void *looker(void *a) { me = (int)(size_t)a; seed = 0x9e3779b97f4a7c15ull * (me + 10 * nr + 1); while (!stop) { look(rnd() & 1 ? rnd() % 100 : rnd() % N); if (!(rnd() & 63)) scan(); } return 0; }
/* Nobody runs code from these pages now: what is there next would be run, too. */
static void lock(int i, int n) { for (int k = 0; k < n; k++) seq[i + k]++; __sync_synchronize(); for (int t = 0; t < THREADS; t++) while (busy[t] > i && busy[t] <= i + n) sched_yield(); }
static void change(void)
{
    int n = 1 + (rnd() & 7 ? rnd() % 4 : rnd() % 80), i = rnd() & 1 ? rnd() % 100 : rnd() % (N - n), k, op = rnd() % 16; char *a = (char *)at(i); if (i + n > N) return; done[1 + (op < 8 ? op / 2 : op - 4) % 11]++;
    lock(i, n);
    switch (op) {
    case 0: case 1: case 2: for (k = 0; k < n; k++) if (prot[i + k] & 2) at(i + k)->tag = tag[i + k] = rnd() | 1; break;
    case 3: case 4: if (mprotect(a, n * PG, PROT_READ | PROT_EXEC)) perror("mprotect"); memset(prot + i, 5, n); break;
    case 5: case 6: case 7: if (mprotect(a, n * PG, 7)) perror("mprotect"); memset(prot + i, 7, n); break;
    case 8: if (munmap(a, n * PG)) perror("munmap"); /* fall through */
    case 9: if (mmap(a, n * PG, 7, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) perror("mmap"); memset(prot + i, 7, n); memset(tag + i, 0, 4 * n); break;
    case 10: case 11: if (madvise(a, n * PG, MADV_DONTNEED)) perror("madvise"); memset(tag + i, 0, 4 * n); break;
    case 12: case 13: {     /* the pages get another place; what was there is gone */
        int j = rnd() % (N - n); if (j < i + n && i < j + n) break; lock(j, n); int one = prot[i]; for (k = 1; k < n && prot[i + k] == one; k++); n = 1; (void)k;
        if (mremap(a, PG, PG, MREMAP_MAYMOVE | MREMAP_FIXED, at(j)) == MAP_FAILED) perror("mremap"); tag[j] = tag[i]; prot[j] = prot[i];
        if (mmap(a, PG, 7, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) perror("mmap"); tag[i] = 0; prot[i] = 7; __sync_synchronize(); for (k = 0; k < N; k++) if (seq[k] & 1) seq[k]++; return; }
    case 14: {              /* a child sees the pages as they were */
        if (rnd() & 7) break; int st; fflush(stdout); pid_t c = fork(); if (!c) { stop = 1; me = THREADS; int bad = 0; for (int r = 0; r < 3; r++) { for (k = 0; k < N; k++) if (at(k)->tag != tag[k]) { bad++; if (bad < 4) printf("WRONG child of %d: page %d: %x instead of %x\n", nr, k, at(k)->tag, tag[k]); } for (k = 0; k < 200; k++) { int j = rnd() % N; if (prot[j] & 2) at(j)->tag = tag[j] = rnd(); } } fflush(stdout); _exit(bad != 0); }
        if (c < 0) break; for (k = 0; k < 300; k++) { int j = rnd() % N; if (j >= i && j < i + n) continue; seq[j]++; __sync_synchronize(); if (prot[j] & 2) at(j)->tag = tag[j] = rnd() | 1; __sync_synchronize(); seq[j]++; }
        if (waitpid(c, &st, 0) != c || st) wrong("a child", 0, st, 0); break; }
    default: break;
    }
    __sync_synchronize(); for (k = 0; k < n; k++) seq[i + k]++;
}
int main(int argc, char **argv)
{
    double secs = argc > 1 ? atof(argv[1]) : 20; int procs = argc > 2 ? atoi(argv[2]) : 4, init = getpid() == 1, bad = 0; uint64_t s0 = argc > 3 ? strtoull(argv[3], 0, 0) : 1; pthread_t t[THREADS]; pid_t c[16];
    setvbuf(stdout, 0, _IOLBF, 0); for (nr = 0; nr < procs; nr++) { c[nr] = fork(); if (!c[nr]) goto child; }
    for (int i = 0; i < procs; i++) { int st; waitpid(c[i], &st, 0); bad |= st; if (st) printf("process %d has ended with %x\n", i, st); }
    printf("FAR TEST (%d bits) %s\n", (int)sizeof(void *) * 8, bad ? "FAIL" : "PASS"); fflush(stdout); if (init) { sleep(1); reboot(RB_AUTOBOOT); } return bad != 0;
child:;
    stack_t ss = { .ss_sp = malloc(65536), .ss_size = 65536 }; (void)ss; struct sigaction sa = { .sa_sigaction = segv, .sa_flags = SA_NODEFER | SA_SIGINFO }; sigaction(SIGSEGV, &sa, 0); sigaction(SIGBUS, &sa, 0); sa.sa_sigaction = other; sigaction(SIGILL, &sa, 0); sigaction(SIGTRAP, &sa, 0); sigaction(SIGFPE, &sa, 0); sigaction(SIGABRT, &sa, 0);
    base = mmap(0, (size_t)N * PG, 7, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); many = mmap(0, (size_t)2000 * PG, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); for (int i = 0; i < 2000; i++) many[(size_t)i * PG] = i; memset(prot, 7, N);
    me = 0; seed = 88172645463325252ull ^ (s0 * 97 + nr + 1) * 0x9e3779b97f4a7c15ull; for (int i = 1; i < THREADS; i++) pthread_create(&t[i], 0, looker, (void *)(size_t)i);
    double end = now() + secs; while (now() < end && wrong_n < 6) for (int i = 0; i < 50; i++) { if (rnd() & 1) change(); else for (int k = 0; k < 8; k++) look(rnd() & 1 ? rnd() % 100 : rnd() % N); }
    stop = 1; for (int i = 1; i < THREADS; i++) pthread_join(t[i], 0);
    printf("process %d: %lu looks, written %lu, rights %lu + %lu + %lu, new %lu + %lu, emptied %lu + %lu, moved %lu + %lu, children %lu, wrong %d\n", nr, done[0], done[1], done[2], done[3], done[4], done[5], done[6], done[7], done[8], done[9], done[10], done[11], wrong_n); fflush(stdout); _exit(wrong_n != 0);
}
