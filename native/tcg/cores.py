#!/usr/bin/env python3
"""cores.py <qemu-src> (after tick.py): three more numbers for the log, each minute.

1. How long the rounds of the main thread took by the clock on the wall.  Windows counts what it really worked.  If the
   first number is much higher, something kept it from working in the middle of its rounds.  (In the logs of build 98 it
   was found at work ten times as often while the mouse moved, but its work was the same.)
2. How much of its core each virtual CPU had.  A core of the Xbox works for two threads, and each gets about two thirds of
   the speed while the other one works, too.  The thread of the log asks one virtual CPU at a random moment, 15 times per
   second, and that one measures how long a small piece of work takes: 12 times 5 us.
3. All threads of the app, and what other programs of the Xbox need.
"""
import re
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("cores.py: %s: expected 1 match, found %d for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("cores: %s OK" % path)


# 1. the rounds of the main thread
s = open(ROOT + "util/main-loop.c").read()
for a, b in (("    uwp_main_busy = 0;\n", "    uwp_main_busy = 0;\n    uwp_main_wall += uwp_main_since ? cpu_get_host_ticks() - uwp_main_since : 0;\n"),
             ("    uwp_main_busy = 1;\n", "    uwp_main_busy = 1;\n    uwp_main_since = cpu_get_host_ticks();\n"),
             ("volatile int uwp_main_busy;\n", "volatile int uwp_main_busy;\nuint64_t uwp_main_wall, uwp_main_since;\n")):
    n = s.count(a)
    if n != (1 if a.startswith("volatile") else 2):
        sys.exit("cores.py: main-loop.c: found %d for %s" % (n, a))
    s = s.replace(a, b)
if '#include "qemu/timer.h"' not in s:
    sys.exit("cores.py: main-loop.c has no clock")
open(ROOT + "util/main-loop.c", "w").write(s)
print("cores: util/main-loop.c OK")

# 2. a virtual CPU on its core
sub("include/hw/core/cpu.h", [("""    bool tick_late;             /* the next tick of Linux was put off, see apic_tick() */
""", """    bool tick_late;             /* the next tick of Linux was put off, see apic_tick() */
    /* How much of its core does this CPU have?  See native/tcg/cores.py */
    uint64_t core_ask;          /* when the thread of the log wanted to know it, 0: it does not */
    uint64_t core_time;         /* all pieces of work together, */
    uint32_t core_looks;        /* how many, */
    uint32_t core_shared;       /* and how many of them took longer than on a core of its own */
""")])
sub("accel/tcg/cpu-exec.c", [("""static inline bool cpu_handle_interrupt(CPUState *cpu,
                                        TranslationBlock **last_tb)
{
""", """uint32_t uwp_core_best = UINT32_MAX;    /* the shortest time that one piece of work ever took */

/* 17 additions in each round, four at a time: nothing is left for the other thread of the core. */
static uint32_t core_piece(void)
{
    uint64_t t = cpu_get_host_ticks();
    uint32_t n = 4000;

    asm volatile("1:\\n\\t"
                 "add $1, %%rax\\n\\tadd $1, %%rdx\\n\\tadd $1, %%rsi\\n\\tadd $1, %%rdi\\n\\t"
                 "add $1, %%rax\\n\\tadd $1, %%rdx\\n\\tadd $1, %%rsi\\n\\tadd $1, %%rdi\\n\\t"
                 "add $1, %%rax\\n\\tadd $1, %%rdx\\n\\tadd $1, %%rsi\\n\\tadd $1, %%rdi\\n\\t"
                 "add $1, %%rax\\n\\tadd $1, %%rdx\\n\\tadd $1, %%rsi\\n\\tadd $1, %%rdi\\n\\t"
                 "dec %0\\n\\tjnz 1b"
                 : "+r" (n) : : "rax", "rdx", "rsi", "rdi", "cc");
    return cpu_get_host_ticks() - t;
}

static void __attribute__((noinline)) core_look(CPUState *cpu)
{
    uint64_t asked = qatomic_xchg(&cpu->core_ask, 0);

    /* It did something else in between, so this is no random moment any more. */
    if (cpu_get_host_ticks() - asked > 400000) {
        return;
    }
    for (int i = 0; i < 12; i++) {
        uint32_t t = core_piece(), best = qatomic_read(&uwp_core_best);

        if (t < best) {
            qatomic_set(&uwp_core_best, t);
            best = t;
        }
        /* Not the first ones: the thread that has asked still works then. */
        if (i >= 6) {
            cpu->core_time += MIN(t, 4ull * best);
            cpu->core_looks++;
            cpu->core_shared += t > best + best / 5;
        }
    }
}

static inline bool cpu_handle_interrupt(CPUState *cpu,
                                        TranslationBlock **last_tb)
{
"""), ("""    qatomic_set_mb(&cpu->neg.icount_decr.u16.high, 0);

    if (unlikely(qatomic_read(&cpu->interrupt_request))) {
""", """    qatomic_set_mb(&cpu->neg.icount_decr.u16.high, 0);

    if (unlikely(qatomic_read(&cpu->core_ask))) {
        core_look(cpu);
    }

    if (unlikely(qatomic_read(&cpu->interrupt_request))) {
""")])
s = open(ROOT + "accel/tcg/cpu-exec.c").read()
if '#include "qemu/timer.h"' not in s:
    s = s.replace('#include "qemu/osdep.h"\n', '#include "qemu/osdep.h"\n#include "qemu/timer.h"\n', 1)
    open(ROOT + "accel/tcg/cpu-exec.c", "w").write(s)

# 3. the threads by name
s = open(ROOT + "util/qemu-thread-win32.c").read()
a = """    if (name && strstr(name, "/TCG")) {
        SetThreadPriority(hThread, THREAD_PRIORITY_ABOVE_NORMAL);
    }
"""
b = "void qemu_thread_create(QemuThread *thread, const char *name,\n"
if s.count(a) != 1 or s.count(b) != 1:
    sys.exit("cores.py: qemu-thread-win32.c: the place where threads start was not found")
s = s.replace(a, a + "    uwp_thread_named(thread->tid, name);\n")
s = s.replace(b, """/* The names of the threads, for the log: see native/tcg/cores.py */
UWPThreadName uwp_thread_names[64];

void uwp_thread_named(unsigned id, const char *name)
{
    static unsigned n;
    UWPThreadName *t;

    /* These come and go all the time, there would soon be no other name left. */
    if (name && !strcmp(name, "worker")) {
        return;
    }
    t = &uwp_thread_names[qatomic_fetch_inc(&n) % ARRAY_SIZE(uwp_thread_names)];
    t->id = 0;
    snprintf(t->name, sizeof(t->name), "%s", name ? name : "?");
    qatomic_store_release(&t->id, id);
}

""" + b)
open(ROOT + "util/qemu-thread-win32.c", "w").write(s)
print("cores: util/qemu-thread-win32.c OK")
sub("include/qemu/thread-win32.h", [("""/* Only valid for joinable threads.  */
HANDLE qemu_thread_get_handle(struct QemuThread *thread);
""", """/* Only valid for joinable threads.  */
HANDLE qemu_thread_get_handle(struct QemuThread *thread);

typedef struct UWPThreadName {
    unsigned id;
    char name[20];
} UWPThreadName;
extern UWPThreadName uwp_thread_names[64];
void uwp_thread_named(unsigned id, const char *name);
""")])

# The lines
F = "target/i386/tcg/system/excp_helper.c"
s = open(ROOT + F).read()
m = re.search(r'    if \(print\) \{\n        fprintf\(stderr, "time, as Windows counts it: main thread %\.1f%%, graphics thread %\.1f%%, virtual CPUs%s\\n",\n'
              r'                100 \* \(now\[0\] - last\[0\]\) / all, 100 \* \(now\[1\] - last\[1\]\) / all, text\);\n    \}\n', s)
if not m:
    sys.exit("cores.py: the line of the real work was not found")
s = s[:m.start()] + """    if (print) {
        fprintf(stderr, "time, as Windows counts it: main thread %.1f%% (its rounds took %.1f%%), graphics thread %.1f%%, virtual CPUs%s\\n",
                100 * (now[0] - last[0]) / all, 100 * (wall - last_wall) / all, 100 * (now[1] - last[1]) / all, text);
    }
    last_wall = wall;
    cpu_threads_line(print);
""" + s[m.end():]
a = "    static ULONG64 last[8], last_clock;\n    ULONG64 now[8] = { 0 }, clock = cpu_get_host_ticks();\n"
if s.count(a) != 1:
    sys.exit("cores.py: the start of the line of the real work was not found")
s = s.replace(a, "    static ULONG64 last[8], last_clock, last_wall;\n    ULONG64 now[8] = { 0 }, clock = cpu_get_host_ticks(), wall = uwp_main_wall;\n")
a = "/*\n * The real work of the threads, as Windows counts it."
if s.count(a) != 1:
    sys.exit("cores.py: the comment of the real work was not found")
s = s.replace(a, """extern uint64_t uwp_main_wall;
extern unsigned long uwp_page_id;       /* the thread of the app's page: see native/uwp_display.c */

typedef struct CPUThread {
    DWORD id;
    ULONG64 cycles, used;
} CPUThread;

static int cpu_thread_cmp(const void *a, const void *b)
{
    const CPUThread *x = a, *y = b;

    return x->used < y->used ? 1 : x->used > y->used ? -1 : 0;
}

/*
 * All threads of the app, and the others on the same Xbox.  An app cannot get a list of its threads, but it may open them,
 * and only them.  So all numbers are tried, which takes a few ms.
 */
static void cpu_threads_line(bool print)
{
    static CPUThread *last;
    static int n_last;
    static ULONG64 last_clock, last_total, last_own;
    static DWORD most = 0x8000;
    CPUThread *now = g_new0(CPUThread, 1024);
    ULONG64 clock = cpu_get_host_ticks(), sum = 0, total = 0, own = 0;
    double all = clock - last_clock;
    FILETIME idle, kernel, user, a, b;
    static double last_secs;
    double secs = get_clock() / 1e9;
    int n = 0, k = 0;

#define FT(x) ((ULONG64)(x).dwHighDateTime << 32 | (x).dwLowDateTime)
    for (DWORD id = 4; id <= most && n < 1024; id += 4) {
        HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, id);

        if (h) {
            if (QueryThreadCycleTime(h, &now[n].cycles)) {
                now[n++].id = id;
                most = MAX(most, MIN(id * 2, 0x100000));
            }
            CloseHandle(h);
        }
    }
    if (GetSystemTimes(&idle, &kernel, &user)) {
        total = FT(kernel) + FT(user) - FT(idle);
    }
    if (GetProcessTimes(GetCurrentProcess(), &a, &b, &kernel, &user)) {
        own = FT(kernel) + FT(user);
    }
    if (last) {
        /* both lists are in the order of the numbers */
        for (int i = 0; i < n; i++) {
            while (k < n_last && last[k].id < now[i].id) {
                k++;
            }
            now[i].used = now[i].cycles - (k < n_last && last[k].id == now[i].id && last[k].cycles <= now[i].cycles ? last[k].cycles : 0);
            sum += now[i].used;
        }
    }
    if (print && last && all > 0) {
        CPUThread *list = g_memdup2(now, n * sizeof(*now));
        GString *s = g_string_new(NULL);
        CPUState *cs;

        qsort(list, n, sizeof(*list), cpu_thread_cmp);
        for (int i = 0; i < n && i < 12 && list[i].used * 200 >= all; i++) {
            DWORD id = list[i].id;
            char name[32] = "";

            if (id == uwp_main_id) {
                snprintf(name, sizeof(name), "main thread");
            } else if (id == uwp_page_id) {
                snprintf(name, sizeof(name), "the app's page");
            } else if (id == uwp_gpu_id) {
                snprintf(name, sizeof(name), "graphics thread");
            } else {
                WITH_RCU_READ_LOCK_GUARD() {
                    CPU_FOREACH(cs) {
                        if (cs->thread_id == id) {
                            snprintf(name, sizeof(name), "virtual CPU %d", cs->cpu_index);
                        }
                    }
                }
                for (int j = 0; !*name && j < ARRAY_SIZE(uwp_thread_names); j++) {
                    if (qatomic_load_acquire(&uwp_thread_names[j].id) == id) {
                        snprintf(name, sizeof(name), "%.19s", uwp_thread_names[j].name);
                    }
                }
            }
            if (!*name) {
                HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, id);

                snprintf(name, sizeof(name), "thread %lu (priority %d)", id, h ? GetThreadPriority(h) : 99);
                if (h) {
                    CloseHandle(h);
                }
            }
            g_string_append_printf(s, "%s%s %.1f%%", s->len ? ", " : "", name, 100 * list[i].used / all);
        }
        fprintf(stderr, "time, the threads of the app (100%% is one CPU of the Xbox): %s; all %d together %.0f%%; other programs of the Xbox %.0f%%\\n",
                s->str, n, 100 * sum / all, MAX(0.0, 1e-5 * ((double)(total - last_total) - (double)(own - last_own)) / MAX(secs - last_secs, 1)));
        g_string_free(s, TRUE);
        g_free(list);
    }
#undef FT
    g_free(last);
    last = now;
    n_last = n;
    last_clock = clock;
    last_total = total;
    last_own = own;
    last_secs = secs;
}

""" + a)
# the thread of the log asks, and says what came out
a = "        now.pictures = qatomic_read(&cpu_times_pictures);\n"
if s.count(a) != 1:
    sys.exit("cores.py: the look at the CPUs was not found")
s = s.replace(a, "        cpu_core_ask();\n" + a)
a = "static void *cpu_times_thread(void *opaque)\n{\n"
if s.count(a) != 1:
    sys.exit("cores.py: the thread of the log was not found")
s = s.replace(a, """extern uint32_t uwp_core_best;

/* One virtual CPU after the other: how much of your core do you have just now?  See core_look() */
static void cpu_core_ask(void)
{
    static unsigned next;
    unsigned n = 0, k = 0;
    CPUState *cs;

    WITH_RCU_READ_LOCK_GUARD() {
        CPU_FOREACH(cs) {
            n++;
        }
        next++;
        CPU_FOREACH(cs) {
            if (k++ == next % MAX(n, 1) && qatomic_read(&cs->time_in) == CPU_TIME_GUEST) {
                qatomic_set(&cs->core_ask, cpu_get_host_ticks());
                smp_wmb();
                qatomic_set(&cs->neg.icount_decr.u16.high, -1);
            }
        }
    }
}

static void cpu_core_line(void)
{
    char speed[80] = "", shared[80] = "";
    int a = 0, b = 0, n = 0;
    CPUState *cs;

    WITH_RCU_READ_LOCK_GUARD() {
        CPU_FOREACH(cs) {
            uint32_t looks = cs->core_looks;

            if (looks >= 30 && a < 60) {
                a += snprintf(speed + a, sizeof(speed) - a, " %.0f%%", 100.0 * uwp_core_best * looks / MAX(cs->core_time, 1));
                b += snprintf(shared + b, sizeof(shared) - b, " %.0f%%", 100.0 * cs->core_shared / looks);
                n++;
            }
            cs->core_looks = cs->core_shared = 0;
            cs->core_time = 0;
        }
    }
    if (n) {
        fprintf(stderr, "time, how much of the speed of a core the virtual CPUs had:%s; the core also worked for others in%s of the looks (a piece of work takes %u ticks)\\n",
                speed, shared, uwp_core_best);
    }
}

""" + a)
a = '                cpu_where_line("the graphics thread did", gpu_does);\n'
if s.count(a) != 1:
    sys.exit("cores.py: the place for the line was not found")
s = s.replace(a, "                cpu_core_line();\n" + a)
open(ROOT + F, "w").write(s)
print("cores: %s OK" % F)
