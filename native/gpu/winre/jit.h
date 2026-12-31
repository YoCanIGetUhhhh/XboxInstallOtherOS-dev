/* jit.h : a program that makes new code all the time, runs it and checks what comes out, like browsers, .NET and the software graphics
   card of Windows.  Each thread has functions of its own in 256-byte places; they call each other, and any of them is replaced at any time. */
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#else
#define _GNU_SOURCE
#include <sys/mman.h>
#include <unistd.h>
#include <pthread.h>
#include <time.h>
#endif
#define JSLOT 256
#define JOPS 12
typedef struct { uint8_t n, op[JOPS], r[JOPS]; uint32_t imm[JOPS]; int32_t to[JOPS]; } jfn;
typedef struct { uint8_t *rw, *rx; int slots, mode; jfn *f; uint32_t s; volatile uint64_t made, ran; volatile uint32_t bad; char what[200]; } jit;
static uint32_t jrnd(jit *j) { j->s ^= j->s << 13; j->s ^= j->s >> 17; return j->s ^= j->s << 5; }

/* mode 0: writable and executable, 1: either the one or the other, 2: the same memory at two places */
static int jmap(jit *j)
{
    size_t len = (size_t)j->slots * JSLOT;
#ifdef _WIN32
    if (j->mode == 2) {
        HANDLE h = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_EXECUTE_READWRITE, 0, (DWORD)len, 0);
        j->rw = MapViewOfFile(h, FILE_MAP_WRITE, 0, 0, len); j->rx = MapViewOfFile(h, FILE_MAP_READ | FILE_MAP_EXECUTE, 0, 0, len); CloseHandle(h);
    } else j->rw = j->rx = VirtualAlloc(0, len, MEM_COMMIT | MEM_RESERVE, j->mode ? PAGE_EXECUTE_READ : PAGE_EXECUTE_READWRITE);
    return j->rw && j->rx;
#else
    if (j->mode == 2) {
        int fd = memfd_create("jit", 0); if (ftruncate(fd, len)) return 0;
        j->rw = mmap(0, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); j->rx = mmap(0, len, PROT_READ | PROT_EXEC, MAP_SHARED, fd, 0); close(fd);
    } else j->rw = j->rx = mmap(0, len, j->mode ? PROT_READ | PROT_EXEC : PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return j->rw != MAP_FAILED && j->rx != MAP_FAILED;
#endif
}
static void junmap(jit *j)
{
    size_t len = (size_t)j->slots * JSLOT;
#ifdef _WIN32
    (void)len; if (j->mode == 2) { UnmapViewOfFile(j->rw); UnmapViewOfFile(j->rx); } else VirtualFree(j->rw, 0, MEM_RELEASE);
#else
    munmap(j->rw, len); if (j->mode == 2) munmap(j->rx, len);
#endif
}
static void jprot(jit *j, uint8_t *p, int write)
{
    if (j->mode != 1) return;
    p = (uint8_t *)((uintptr_t)p & ~4095ull);
#ifdef _WIN32
    DWORD old; VirtualProtect(p, 4096, write ? PAGE_READWRITE : PAGE_EXECUTE_READ, &old); if (!write) FlushInstructionCache(GetCurrentProcess(), p, 4096);
#else
    mprotect(p, 4096, write ? PROT_READ | PROT_WRITE : PROT_READ | PROT_EXEC);
#endif
}
static void j32(uint8_t **p, uint32_t v) { memcpy(*p, &v, 4); *p += 4; }

/* Function @i becomes a new one.  Only those with a smaller i & 3 are called. */
static void jmake(jit *j, int i)
{
    jfn *f = &j->f[i]; uint8_t b[JSLOT], *p = b, *at = j->rw + (size_t)i * JSLOT;
    f->n = 3 + jrnd(j) % (JOPS - 3); *p++ = 0x89; *p++ = 0xc8;                       /* mov eax, ecx */
    for (int k = 0; k < f->n; k++) {
        int o = jrnd(j) % 9; uint32_t v = jrnd(j); f->imm[k] = v; f->r[k] = 1 + v % 31;
        if (o == 8 && !(i & 3)) o = 1;
        f->op[k] = o;
        switch (o) {
        case 0: *p++ = 0x05; j32(&p, v); break;                                      /* add eax, v */
        case 1: *p++ = 0x35; j32(&p, v); break;                                      /* xor eax, v */
        case 2: *p++ = 0xc1; *p++ = 0xc0; *p++ = f->r[k]; break;                     /* rol eax, r */
        case 3: *p++ = 0x69; *p++ = 0xc0; j32(&p, v | 1); break;                     /* imul eax, eax, v | 1 */
        case 4: *p++ = 0xa9; j32(&p, 1u << (v & 31)); *p++ = 0x74; *p++ = 5; *p++ = 0x05; j32(&p, v); break;      /* test; jz; add */
        case 5: *p++ = 0x8d; *p++ = 0x84; *p++ = 0x40; j32(&p, v); break;            /* lea eax, [rax + 2 * rax + v] */
        case 6: *p++ = 0x2d; j32(&p, v); break;                                      /* sub eax, v */
        case 7: *p++ = 0x0f; *p++ = 0xc8; break;                                     /* bswap eax */
        case 8: {                                                                    /* mov ecx, eax; sub rsp, 40; call; add rsp, 40 */
            int t = (int)(v % (uint32_t)(j->slots / 4)) * 4 + (int)(jrnd(j) % (uint32_t)(i & 3)); f->to[k] = t;
            static const uint8_t a[] = { 0x89, 0xc1, 0x48, 0x83, 0xec, 0x28, 0xe8 }; memcpy(p, a, 7); p += 7;
            j32(&p, (uint32_t)((int64_t)t * JSLOT - ((int64_t)i * JSLOT + (p - b) + 4))); static const uint8_t c[] = { 0x48, 0x83, 0xc4, 0x28 }; memcpy(p, c, 4); p += 4; break; }
        }
    }
    *p++ = 0xc3; jprot(j, at, 1); memcpy(at, b, p - b); jprot(j, at, 0); j->made++;
}
static uint32_t jeval(jit *j, int i, uint32_t x)
{
    jfn *f = &j->f[i];
    for (int k = 0; k < f->n; k++) {
        uint32_t v = f->imm[k];
        switch (f->op[k]) {
        case 0: x += v; break; case 1: x ^= v; break; case 2: x = x << f->r[k] | x >> (32 - f->r[k]); break; case 3: x *= v | 1; break;
        case 4: if (x & 1u << (v & 31)) x += v; break; case 5: x = 3 * x + v; break; case 6: x -= v; break; case 7: x = __builtin_bswap32(x); break; case 8: x = jeval(j, f->to[k], x); break;
        }
    }
    return x;
}
/* One of @churn runs makes a new function; the whole memory is given back and taken again after @again new ones */
static void jwork(jit *j, int churn, unsigned again, int rounds)
{
    static const int hot = 300;
    for (int r = 0; r < rounds; r++) {
        int i = jrnd(j) % 4 ? jrnd(j) % hot : jrnd(j) % j->slots;                    /* some run often and get old, most only a few times */
        if (jrnd(j) % churn == 0) { jmake(j, i); if (again && j->made % again == 0) { junmap(j); if (!jmap(j)) { j->bad++; return; } if (j->mode == 1) { size_t len = (size_t)j->slots * JSLOT; (void)len; } for (int k = 0; k < j->slots; k++) jmake(j, k); } }
        uint32_t x = jrnd(j), want = jeval(j, i, x), got = ((uint32_t
#ifdef _WIN32
            (*)(uint32_t))(j->rx + (size_t)i * JSLOT))(x);
#else
            (__attribute__((ms_abi)) *)(uint32_t))(j->rx + (size_t)i * JSLOT))(x);
#endif
        j->ran++;
        if (got != want) { if (!j->bad++) snprintf(j->what, sizeof j->what, "function %d of %d (mode %d): %x instead of %x, %llu made, %llu run", i, j->slots, j->mode, got, want, (unsigned long long)j->made, (unsigned long long)j->ran); }
    }
}
static int jinit(jit *j, int slots, int mode, uint32_t seed)
{
    memset(j, 0, sizeof *j); j->slots = slots; j->mode = mode; j->s = seed; j->f = calloc(slots, sizeof(jfn)); if (!j->f || !jmap(j)) return 0;
    for (int k = 0; k < slots; k++) jmake(j, k);
    return 1;
}
