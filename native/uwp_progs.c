/*
 * Which programs of Windows start and end in Linux: for the log.
 *
 * A game that ends before it has shown anything says nothing, because Proton switches the messages of Wine off.  But each program of
 * Windows is a program of Linux too: it tells Linux its name (prctl) and, when it ends, the code that Windows would get (exit_group),
 * and it asks Linux for each library that it looks for.  The engine reads these calls while they pass by; it changes nothing.
 *
 * Only the names of programs and libraries get into the log: no folders, and nothing of what a program is started with.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "qemu/osdep.h"
#include "qemu/atomic.h"
#include "qemu/cutils.h"
#include "qemu/processor.h"
#include "qemu/error-report.h"
#include "cpu.h"
#include "exec/exec-all.h"
#include "exec/cpu_ldst.h"

#define PROGRAMS     48
#define LIBRARIES    72
#define YOUNG        (60 * G_TIME_SPAN_SECOND)  /* for so long the libraries of a program are written down */
#define LINES        400                        /* not more than this in the log */

int uwp_progs_young;                            /* there are programs whose libraries are written down */
void uwp_progs_call(CPUX86State *env, int way, uintptr_t ra);
void uwp_progs_done(CPUX86State *env);

static int lock, lines;
static struct Program {
    uint64_t memory;                            /* its page table, 0: free */
    int64_t since;
    bool of_wine, young, often;
    char name[48];
    int libraries;
    struct { char name[26]; bool there; } library[LIBRARIES];
} programs[PROGRAMS];
static struct { uint64_t memory, stack; int program, library; } looks[32];      /* calls that Linux is working on */
static unsigned turn;

/* These belong to Wine and Proton: only an end with an error is of interest */
static const char of_wine[] = "|services.exe|winedevice.exe|plugplay.exe|svchost.exe|rpcss.exe|explorer.exe|tabtip.exe|conhost.exe|steam.exe|wineboot.exe|"
                              "rundll32.exe|winemenubuilder.exe|start.exe|xalia.exe|regsvr32.exe|";

static uint64_t memory_of(CPUX86State *env)
{
    return env->cr[3] & 0x000fffffffffe000ull;
}

/* A text out of the memory of the program.  false: it is not there or too long */
static bool text(CPUX86State *env, vaddr at, char *to, size_t size, uintptr_t ra)
{
    int mmu = cpu_mmu_index(env_cpu(env), false);

    for (int n = 0; n < size; ) {
        int part = MIN((vaddr)(size - n), -(at | TARGET_PAGE_MASK));
        void *p = NULL;
        char *end;

        if (probe_access_flags(env, at, part, MMU_DATA_LOAD, mmu, true, &p, ra) || !p) {
            return false;
        }
        end = memchr(p, 0, part);
        memcpy(to + n, p, end ? end - (char *)p + 1 : part);
        if (end) {
            return true;
        }
        n += part;
        at += part;
    }
    return false;
}

/* What comes after the last / or \\, in small letters if @small.  false: that is too long */
static bool last_part(const char *path, char *to, size_t size, bool small)
{
    const char *s = path;
    int n;

    for (const char *p = path; *p; p++) {
        s = *p == '/' || *p == '\\' ? p + 1 : s;
    }
    for (n = 0; s[n] && n < size - 1; n++) {
        to[n] = s[n] < 32 || s[n] == 127 ? '?' : small ? g_ascii_tolower(s[n]) : s[n];
    }
    to[n] = 0;
    return !s[n];
}

static bool ends_with(const char *s, const char *end)
{
    size_t n = strlen(s), k = strlen(end);

    return n > k && !g_ascii_strcasecmp(s + n - k, end);
}

/* The name that a program of Windows gives itself.  Some kinds of Wine add what it was started with: that does not belong here. */
static bool program_name(CPUX86State *env, vaddr at, char *to, size_t size, uintptr_t ra)
{
    char line[1024];

    if (!text(env, at, line, sizeof(line), ra)) {
        return false;
    }
    for (char *p = line; *p; p++) {
        if (!g_ascii_strncasecmp(p, ".exe", 4) && (!p[4] || p[4] == ' ' || p[4] == '"')) {
            p[4] = 0;
            return last_part(line, to, size, false);
        }
    }
    return false;
}

static struct Program *program_of(uint64_t memory)
{
    for (int i = 0; i < PROGRAMS; i++) {
        if (programs[i].memory == memory) {
            return &programs[i];
        }
    }
    return NULL;
}

static void old_enough(struct Program *p)
{
    if (p->young) {
        p->young = false;
        qatomic_dec(&uwp_progs_young);
    }
}

static const char *meaning(uint32_t code)
{
    switch (code) {
    case 0xc0000135: return ": a library is missing";
    case 0xc0000139: return ": a library is too old, or not the right one";
    case 0xc000007b: return ": a library is of the wrong kind";
    case 0xc0000142: return ": a library has refused to start";
    case 0xc0000005: return ": an error in its memory";
    case 0xc000001d: return ": an instruction that the processor does not have";
    case 0xc00000fd: return ": its stack was full";
    case 0xc0000409: return ": it has stopped itself after an error";
    case 0xc0000017: return ": not enough memory";
    case 0x40010004: case 0xc000013a: return ": closed from outside";
    default: return "";
    }
}

/* The libraries that were (not) there, the newest last */
static void list(const struct Program *p, bool there, int most)
{
    char s[700];
    int pos = 0, skip = -most;

    for (int i = 0; i < p->libraries; i++) {
        skip += p->library[i].there == there;
    }
    for (int i = 0; i < p->libraries && pos < sizeof(s) - 40; i++) {
        if (p->library[i].there == there && skip-- <= 0) {
            pos += snprintf(s + pos, sizeof(s) - pos, "%s %s", pos ? "," : "", p->library[i].name);
        }
    }
    if (pos) {
        info_report("game: %s %s%s", p->name, there ? "found last" : "looked in vain for", s);
    }
}

/* How many times a program with this name has started: an installer can start a small one a hundred times */
static unsigned times(const char *name)
{
    static struct {
        char name[32];
        unsigned n;
    } seen[32];
    static unsigned at;

    for (int i = 0; i < ARRAY_SIZE(seen); i++) {
        if (!g_ascii_strncasecmp(seen[i].name, name, sizeof(seen[i].name) - 1)) {
            return ++seen[i].n;
        }
    }
    pstrcpy(seen[at].name, sizeof(seen[at].name), name);
    seen[at].n = 1;
    at = (at + 1) % ARRAY_SIZE(seen);
    return 1;
}

/* A program of Windows tells its name */
static void begins(uint64_t memory, const char *name)
{
    struct Program *p = program_of(memory), *oldest = programs;
    char mark[64];

    for (int i = 0; i < PROGRAMS && !p; i++) {
        p = !programs[i].memory ? &programs[i] : NULL;
        oldest = programs[i].since < oldest->since ? &programs[i] : oldest;
    }
    p = p ? p : oldest;
    old_enough(p);
    p->memory = memory;
    p->since = g_get_monotonic_time();
    p->libraries = 0;
    pstrcpy(p->name, sizeof(p->name), name);
    snprintf(mark, sizeof(mark), "|%s|", name);
    for (int i = 0; mark[i]; i++) {
        mark[i] = g_ascii_tolower(mark[i]);
    }
    p->of_wine = strstr(of_wine, mark);
    if (!p->of_wine) {
        p->young = true;
        qatomic_inc(&uwp_progs_young);
        p->often = times(name) > 2;
        if (!p->often && lines++ < LINES) {
            info_report("game: %s starts", p->name);
        }
    }
}

static void ends(struct Program *p, uint32_t code)
{
    double s = (g_get_monotonic_time() - p->since) / 1e6;

    if ((code || (!p->of_wine && (!p->often || s > 60))) && lines++ < LINES) {
        info_report("game: %s has ended after %.1f s, code %x%s", p->name, s, code, meaning(code));
        if (!p->of_wine && !p->often && (code || s < 15)) {
            list(p, false, 24);
            list(p, true, 8);
        }
    }
    old_enough(p);
    p->memory = 0;
}

/* A program looks for a file.  Linux answers in uwp_progs_done(). */
static void looks_for(CPUX86State *env, struct Program *p, const char *name)
{
    uint64_t memory = memory_of(env), stack = env->regs[R_ESP];
    int k = 0, l;

    while (k < p->libraries && strcmp(p->library[k].name, name)) {
        k++;
    }
    if (k == LIBRARIES || (k < p->libraries && p->library[k].there)) {
        return;
    }
    if (k == p->libraries) {
        pstrcpy(p->library[k].name, sizeof(p->library[k].name), name);
        p->library[k].there = false;
        p->libraries++;
    }
    for (l = 0; l < ARRAY_SIZE(looks) && (looks[l].memory != memory || looks[l].stack != stack); l++) {
    }
    for (int i = 0; l == ARRAY_SIZE(looks) && i < ARRAY_SIZE(looks); i++) {
        l = !looks[i].memory ? i : l;
    }
    l = l == ARRAY_SIZE(looks) ? turn++ % ARRAY_SIZE(looks) : l;
    looks[l].memory = memory;
    looks[l].stack = stack;
    looks[l].program = p - programs;
    looks[l].library = k;
}

/* A program calls Linux, from helper_syscall() and helper_sysenter().  @way: 0: 64 bit, 1: 32 bit with syscall, 2: 32 bit with sysenter */
void uwp_progs_call(CPUX86State *env, int way, uintptr_t ra)
{
    uint32_t number = env->regs[R_EAX];
    uint64_t memory = memory_of(env), one, two;
    struct Program *p;
    char name[48];
    bool named = false;
    enum { NAME, END, NEW, FIRST, SECOND } what;

    if (!way) {
        one = env->regs[R_EDI];
        two = env->regs[R_ESI];
        what = number == 157 ? NAME : number == 231 ? END : number == 12 ? NEW : number == 257 || number == 262 || number == 332 ? SECOND : FIRST;
    } else {
        one = (uint32_t)env->regs[R_EBX];
        two = (uint32_t)env->regs[way == 1 ? R_EBP : R_ECX];
        what = number == 172 ? NAME : number == 252 ? END : number == 45 ? NEW : number == 295 || number == 300 || number == 383 ? SECOND : FIRST;
    }
    if (what == NAME) {
        if ((uint32_t)one != 15 || !program_name(env, two, name, sizeof(name), ra)) {
            return;
        }
    } else if (what == NEW && one) {
        return;
    } else if (what >= FIRST) {
        char path[1024];

        named = text(env, what == FIRST ? one : two, path, sizeof(path), ra) &&
                last_part(path, name, sizeof(programs->library->name), true) && ends_with(name, ".dll");
        if (!named) {
            return;
        }
    }

    while (qatomic_xchg(&lock, 1)) {
        cpu_relax();
    }
    p = program_of(memory);
    if (what == NAME) {
        begins(memory, name);
    } else if (p && what == END) {
        ends(p, one);
    } else if (p && what == NEW) {
        /* Another program begins with this page table: that one is gone, and nobody has seen how */
        old_enough(p);
        p->memory = 0;
    } else if (named) {
        for (int i = 0; i < PROGRAMS; i++) {
            if (programs[i].young && g_get_monotonic_time() - programs[i].since > YOUNG) {
                old_enough(&programs[i]);
            }
        }
        if (p && p->young) {
            looks_for(env, p, name);
        }
    }
    qatomic_store_release(&lock, 0);
}

/* Linux goes back to a program: from helper_sysret() */
void uwp_progs_done(CPUX86State *env)
{
    uint64_t memory = memory_of(env), stack = env->regs[R_ESP];

    for (int i = 0; i < ARRAY_SIZE(looks); i++) {
        if (looks[i].memory == memory && looks[i].stack == stack) {
            while (qatomic_xchg(&lock, 1)) {
                cpu_relax();
            }
            if (looks[i].memory == memory && looks[i].stack == stack) {
                struct Program *p = &programs[looks[i].program];

                if (p->memory == memory && looks[i].library < p->libraries && (int32_t)env->regs[R_EAX] >= 0) {
                    p->library[looks[i].library].there = true;
                }
                looks[i].memory = 0;
            }
            qatomic_store_release(&lock, 0);
            return;
        }
    }
}
