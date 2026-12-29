/*
 * bigspace: programs that use much memory while Linux changes their page tables all the time.  Each thread has an own part of the
 * memory and knows what must be in each page; parts are thrown away, moved, made read-only, shared with a child, and looked at
 * again.  A page that is read through an old address has the wrong number.   bigspace [MB per thread] [seconds]
 */
#define _GNU_SOURCE
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

#define PG 4096
#ifdef __x86_64__
#define REG_PC REG_RIP
#else
#define REG_PC REG_EIP
#endif
static int mb = 64, secs = 4, threads;
static volatile int errors;
static volatile unsigned long all_ops, all_reads;
static __thread sigjmp_buf back;
static __thread volatile int expect;

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void on_fault(int sig, siginfo_t *i, void *c) { if (expect) { expect = 0; siglongjmp(back, 1); } char t[160]; int n = snprintf(t, sizeof t, "BIGSPACE unexpected signal %d code %d at %p, instruction %#lx, error %#lx\n", sig, i->si_code, i->si_addr, (long)((ucontext_t *)c)->uc_mcontext.gregs[REG_PC], (long)((ucontext_t *)c)->uc_mcontext.gregs[REG_ERR]); if (write(1, t, n) < 0) { } _exit(1); }
static uint32_t rnd(uint32_t *s) { *s ^= *s << 13; *s ^= *s >> 17; *s ^= *s << 5; return *s; }

typedef struct { char *p; uint32_t *is; uint8_t *ro; size_t n; uint32_t seed, next; } Part;

static void put(Part *a, size_t i) { uint32_t v = ++a->next, o = ((size_t)v * 52 + 4) % (PG - 8) & ~3u; *(volatile uint32_t *)(a->p + i * PG) = v; *(volatile uint32_t *)(a->p + i * PG + o) = v; a->is[i] = v; }
static int look(Part *a, size_t i, const char *what)
{
    uint32_t o = ((size_t)a->is[i] * 52 + 4) % (PG - 8) & ~3u, x = *(volatile uint32_t *)(a->p + i * PG), y = *(volatile uint32_t *)(a->p + i * PG + o);
    if (x == a->is[i] && y == a->is[i]) return 0;
    printf("BIGSPACE page %zu %s: %u %u, not %u\n", i, what, x, y, a->is[i]); fflush(stdout); __sync_fetch_and_add(&errors, 1); return 1;
}
static void *run(void *arg)
{
    Part a = { .n = (size_t)mb << 8, .seed = 77 + 1000 * (uint32_t)(uintptr_t)arg }; uint32_t *s = &a.seed; double end = now() + secs; unsigned long ops = 0, reads = 0;
    a.p = mmap(NULL, a.n * PG, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); a.is = calloc(a.n, 4); a.ro = calloc(a.n, 1); if (a.p == MAP_FAILED) { printf("BIGSPACE no memory\n"); errors++; return NULL; }
    for (size_t i = 0; i < a.n; i++) put(&a, i);
    while (now() < end && errors < 20) {
        size_t len = rnd(s) % 3 ? rnd(s) % 30 + 1 : rnd(s) % 400 + 1, at = rnd(s) % (a.n - len), to; char *q = a.p + at * PG; ops++;
        switch (rnd(s) % 8) {
        case 0: madvise(q, len * PG, MADV_DONTNEED); for (size_t i = 0; i < len; i++) a.is[at + i] = 0; break;
        case 1: mmap(q, len * PG, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0); for (size_t i = 0; i < len; i++) { a.is[at + i] = 0; a.ro[at + i] = 0; } break;
        case 2: /* move it to another place, and new pages in its place */
            to = rnd(s) % (a.n - len); if (to + len > at && at + len > to) break;
            for (size_t i = 0; i < len; i++) if (a.ro[at + i] != a.ro[at]) goto none;       /* one piece for Linux */
            if (mremap(q, len * PG, len * PG, MREMAP_MAYMOVE | MREMAP_FIXED, a.p + to * PG) == MAP_FAILED) {
                /* Linux before 6.17 cannot move several pieces at once, and then the other place is empty */
                mmap(a.p + to * PG, len * PG, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0); memset(a.is + to, 0, len * 4); memset(a.ro + to, 0, len); none: break; }
            memcpy(a.is + to, a.is + at, len * 4); memset(a.ro + to, a.ro[at], len);
            mmap(q, len * PG, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0); memset(a.is + at, 0, len * 4); memset(a.ro + at, 0, len); break;
        case 3: case 4:
            mprotect(q, len * PG, PROT_READ); memset(a.ro + at, 1, len); to = at + rnd(s) % len;
            if (!sigsetjmp(back, 1)) { expect = 1; *(volatile uint32_t *)(a.p + to * PG) = 12345; expect = 0; printf("BIGSPACE page %zu could be written\n", to); __sync_fetch_and_add(&errors, 1); }
            if (rnd(s) % 4) { mprotect(q, len * PG, PROT_READ | PROT_WRITE); memset(a.ro + at, 0, len); } break;
        case 5: for (int k = 0; k < 200; k++) { size_t i = rnd(s) % a.n; if (!a.ro[i]) put(&a, i); } break;
        case 6:
            if (rnd(s) % 8 == 0) { pid_t c = fork(); if (!c) { int bad = 0; for (int k = 0; k < 3000; k++) bad += look(&a, rnd(s) % a.n, "in the child"); fflush(stdout); _exit(bad != 0); }
                for (int k = 0; k < 500; k++) { size_t i = rnd(s) % a.n; if (!a.ro[i]) put(&a, i); } int st = 1; waitpid(c, &st, 0); if (st) __sync_fetch_and_add(&errors, 1); } break;
        default: mprotect(q, len * PG, PROT_READ | PROT_WRITE); memset(a.ro + at, 0, len); break;
        }
        for (size_t i = 0; i < len && i < 60; i++) look(&a, at + i, "changed a moment ago");
        for (int k = 0; k < 400; k++) look(&a, rnd(s) % a.n, "anywhere"); reads += 460;
        if (ops % 3000 == 0) {      /* Linux allows 65530 pieces for a program */
            if (mmap(a.p, a.n * PG, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) { printf("BIGSPACE cannot begin again\n"); __sync_fetch_and_add(&errors, 1); break; }
            memset(a.is, 0, a.n * 4); memset(a.ro, 0, a.n); for (size_t i = 0; i < a.n; i++) put(&a, i);
        }
        if (ops % 64 == 0) { for (size_t i = 0; i < a.n; i++) look(&a, i, "all of them"); reads += a.n; }
    }
    __sync_fetch_and_add(&all_ops, ops); __sync_fetch_and_add(&all_reads, reads); return NULL;
}
int main(int c, char **v)
{
    pthread_t t[8]; struct sigaction sa = { .sa_sigaction = on_fault, .sa_flags = SA_SIGINFO | SA_NODEFER }; sigaction(SIGSEGV, &sa, NULL); sigaction(SIGBUS, &sa, NULL);
    if (c > 1) mb = atoi(v[1]); if (c > 2) secs = atoi(v[2]); threads = sysconf(_SC_NPROCESSORS_ONLN); if (threads > 4) threads = 4;
    for (long i = 0; i < threads; i++) pthread_create(&t[i], NULL, run, (void *)i); for (int i = 0; i < threads; i++) pthread_join(t[i], NULL);
    printf("BIGSPACE TEST %s (%d bit, %d threads with %d MB each, %lu changes, %lu pages looked at, %d errors)\n", errors ? "FAIL" : "PASS", (int)sizeof(long) * 8, threads, mb, all_ops, all_reads, errors); return errors != 0;
}
