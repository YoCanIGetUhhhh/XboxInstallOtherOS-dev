/*
 * A file of the app for Proton, instead of one of its own.
 *
 * Proton copies its libraries for Direct3D (DXVK) into the folder of a game each time that it starts one.  They need Vulkan, and Linux
 * in this virtual PC only has a Vulkan that the processor draws.  Direct3D 10 and 11 have nothing better, but for Direct3D 8 and 9
 * Wine's own libraries draw with OpenGL, so with the graphics card, and Proton only offers to use them for all versions at once.
 *
 * So at every start the app hands Linux two small libraries that load Wine's own ones (native/guest/d3d.c), as files that only live in
 * memory, and when Proton's script opens DXVK's d3d9.dll or d3d8.dll to copy it, the name that Linux gets to see is the one of ours.
 * If Linux cannot open that (for example in a box without /dev/shm), the program opens its own file, as if nothing had been here.
 * Nothing on the disk of Linux is changed, and nothing has to be set for a game.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "qemu/osdep.h"
#include "qemu/atomic.h"
#include "qemu/processor.h"
#include "qemu/error-report.h"
#include "cpu.h"
#include "exec/exec-all.h"
#include "exec/cpu_ldst.h"

#define OURS         "/dev/shm/xbox-vm-d3d%d.dll"
#define OURS_LAST    "xbox-vm-d3d32.dll"        /* the last one that Linux writes, see GuestSettings() in MainPage.xaml.cs */

#define SYS_OPEN     2                          /* numbers and flags of Linux, 64 bit */
#define SYS_OPENAT   257
#define OPEN_CREATE  0100
#define OPEN_READ    02000000                   /* only to read, and not for programs that this one starts: what Python uses */

void uwp_files_call(CPUX86State *env, uint64_t next, uintptr_t ra);
void uwp_files_done(CPUX86State *env);
int uwp_files_open;                             /* calls that are on their way with another name */

static bool ready;                              /* Linux has our files */
static int lock;
static struct Call {
    uint64_t memory, next, stack, name;
    uint32_t number;
    bool own;                                   /* ours could not be opened: the next try is for its own file */
} calls[16];
static unsigned turn;

static uint64_t memory_of(CPUX86State *env)     /* which program: its page table */
{
    return env->cr[3] & 0x000fffffffffe000ull;
}

static struct Call *find(CPUX86State *env, uint64_t next)
{
    for (int i = 0; i < ARRAY_SIZE(calls); i++) {
        if (calls[i].next == next && calls[i].stack == env->regs[R_ESP] && calls[i].memory == memory_of(env)) {
            return &calls[i];
        }
    }
    return NULL;
}

/* Text out of the memory of the program.  Returns its length, -1: it is not there or too long. */
static int text(CPUX86State *env, vaddr at, char *to, int size, int mmu, uintptr_t ra)
{
    for (int n = 0; n < size; ) {
        int part = MIN((vaddr)(size - n), -(at | TARGET_PAGE_MASK));
        void *p = NULL;
        char *end;

        if (probe_access_flags(env, at, part, MMU_DATA_LOAD, mmu, true, &p, ra) || !p) {
            return -1;
        }
        end = memchr(p, 0, part);
        memcpy(to + n, p, end ? end - (char *)p + 1 : part);
        if (end) {
            return n + (end - (char *)p);
        }
        n += part;
        at += part;
    }
    return -1;
}

/* A 64 bit program calls Linux to open a file: from helper_syscall() */
void uwp_files_call(CPUX86State *env, uint64_t next, uintptr_t ra)
{
    int mmu = cpu_mmu_index(env_cpu(env), false), n, bits;
    uint32_t number = env->regs[R_EAX], flags = env->regs[number == SYS_OPENAT ? R_EDX : R_ESI];
    int name = number == SYS_OPENAT ? R_ESI : R_EDI;
    char path[1024], ours[64], *dxvk;
    vaddr to;
    void *p = NULL;
    struct Call *c;

    if (ready ? flags != OPEN_READ : !(flags & OPEN_CREATE)) {
        return;
    }
    n = text(env, env->regs[name], path, sizeof(path), mmu, ra);
    if (!ready) {
        if (n >= (int)strlen(OURS_LAST) && !strcmp(path + n - strlen(OURS_LAST), OURS_LAST)) {
            ready = true;
            info_report("Linux has the libraries for Direct3D 8 and 9");
        }
        return;
    }
    if (n < 16 || (strcmp(path + n - 9, "/d3d9.dll") && strcmp(path + n - 9, "/d3d8.dll")) || !(dxvk = strstr(path, "/dxvk/"))) {
        return;
    }
    if (strstr(dxvk, "/x86_64-windows/") || (!strstr(dxvk, "-windows/") && strstr(path, "/lib64/"))) {
        bits = 64;
    } else if (strstr(dxvk, "/i386-windows/") || (!strstr(dxvk, "-windows/") && strstr(path, "/lib/"))) {
        bits = 32;
    } else {
        return;
    }

    while (qatomic_xchg(&lock, 1)) {
        cpu_relax();
    }
    c = find(env, next);
    if (c) {
        /* the second try, see below; or an old entry: this call never came back the usual way */
        bool own = c->own;

        memset(c, 0, sizeof(*c));
        qatomic_dec(&uwp_files_open);
        if (own) {
            goto out;
        }
    }
    /* The other name goes onto the stack of the program, far below what it uses */
    snprintf(ours, sizeof(ours), OURS, bits);
    to = (env->regs[R_ESP] - 2048) & ~63ull;
    if (probe_access_flags(env, to, sizeof(ours), MMU_DATA_STORE, mmu, true, &p, ra) || !p) {
        goto out;
    }
    for (int i = 0; i <= strlen(ours); i++) {
        cpu_stb_mmuidx_ra(env, to + i, ours[i], mmu, ra);
    }
    c = &calls[turn++ % ARRAY_SIZE(calls)];
    for (int i = 0; c->next && i < ARRAY_SIZE(calls); i++) {
        if (!calls[i].next) {
            c = &calls[i];
        }
    }
    if (!c->next) {
        qatomic_inc(&uwp_files_open);       /* otherwise an old one is given up */
    }
    c->memory = memory_of(env);
    c->next = next;
    c->stack = env->regs[R_ESP];
    c->name = env->regs[name];
    c->number = number;
    c->own = false;
    env->regs[name] = to;
out:
    qatomic_store_release(&lock, 0);
}

/* Linux goes back to a 64 bit program: from helper_sysret() */
void uwp_files_done(CPUX86State *env)
{
    static int said;
    int64_t result = env->regs[R_EAX];
    struct Call *c;

    while (qatomic_xchg(&lock, 1)) {
        cpu_relax();
    }
    c = find(env, env->regs[R_ECX]);
    if (c && !c->own) {
        if (result < 0) {
            /* The same call again, for the file of the program itself */
            env->regs[R_EAX] = c->number;
            env->regs[c->number == SYS_OPENAT ? R_ESI : R_EDI] = c->name;
            env->regs[R_ECX] -= 2;
            c->own = true;
        } else {
            memset(c, 0, sizeof(*c));
            qatomic_dec(&uwp_files_open);
        }
        if (said++ < 4) {
            info_report("Proton %s", result < 0 ? "keeps DXVK for Direct3D 8 and 9" : "gets Direct3D 8 and 9 that draw with the graphics card");
        }
    }
    qatomic_store_release(&lock, 0);
}
