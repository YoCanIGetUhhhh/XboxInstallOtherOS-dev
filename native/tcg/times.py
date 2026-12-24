#!/usr/bin/env python3
"""times.py <qemu-src>: one line per minute in the log says what the virtual CPUs spend their time on.

A thread looks 250 times per second what each virtual CPU is doing, so it costs nothing.  The line shows whether programs,
Linux itself, new code or something else is the limit on the Xbox.  UWP_TIMES=0 switches it off.
"""
import re
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new, *want in pairs:
        n = s.count(old)
        if n != (want[0] if want else 1):
            sys.exit("times.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("times: %s OK" % path)


sub("include/hw/core/cpu.h", [("""    /* TODO Move common fields from CPUArchState here. */
    int cpu_index;
""", """    /* What this CPU is doing (CPU_TIME_*), and how many blocks it has translated: see cpu_times_thread() */
    uint8_t time_in;
    uint32_t time_blocks;

    /* TODO Move common fields from CPUArchState here. */
    int cpu_index;
"""), ("""/* Validate placement of CPUNegativeOffsetState. */
""", """enum {
    CPU_TIME_OTHER,         /* the main loop of the CPU */
    CPU_TIME_GUEST,         /* generated code: programs */
    CPU_TIME_KERNEL,        /* generated code: the kernel of the guest */
    CPU_TIME_TRANSLATE,
    CPU_TIME_PAGES,         /* page tables of the guest */
    CPU_TIME_DEVICE,
    CPU_TIME_LOCK,          /* waits for the lock of all devices */
    CPU_TIME_IDLE,
    CPU_TIME_NUM
};

typedef struct CPUTimeGuard {
    uint8_t *in, old;
} CPUTimeGuard;

static inline void cpu_time_end(CPUTimeGuard *g)
{
    *g->in = g->old;
}

/* Until the end of this block of the program, @cpu does @what. */
#define CPU_TIME_GUARD(cpu, what)                                               \\
    __attribute__((cleanup(cpu_time_end), unused)) CPUTimeGuard time_guard =    \\
        { &(cpu)->time_in, (cpu)->time_in };                                    \\
    (cpu)->time_in = (what)

void cpu_times_start(void);

/* Validate placement of CPUNegativeOffsetState. */
""")])

sub("accel/tcg/cpu-exec.c", [("""    ret = tcg_qemu_tb_exec(cpu_env(cpu), tb_ptr);
""", """    cpu->time_in = CPU_TIME_GUEST;
    ret = tcg_qemu_tb_exec(cpu_env(cpu), tb_ptr);
    cpu->time_in = CPU_TIME_OTHER;
"""), ("""        cpu_exec_longjmp_cleanup(cpu);
    }

    return cpu_exec_loop(cpu, sc);
""", """        cpu->time_in = CPU_TIME_OTHER;
        cpu_exec_longjmp_cleanup(cpu);
    }

    return cpu_exec_loop(cpu, sc);
""")])
s = open(ROOT + "accel/tcg/cpu-exec.c").read()
i = s.index("cpu_exec_loop(CPUState *cpu")
a = "                tb = tb_gen_code(cpu, pc, cs_base, flags, cflags);\n"
if s.count(a) != 1 or s.index(a) < i:
    sys.exit("times.py: tb_gen_code() in cpu_exec_loop() not found")
s = s.replace(a, "                cpu->time_in = CPU_TIME_TRANSLATE;\n" + a +
              "                cpu->time_in = CPU_TIME_OTHER;\n                cpu->time_blocks++;\n")
open(ROOT + "accel/tcg/cpu-exec.c", "w").write(s)

sub("accel/tcg/cputlb.c", [("    BQL_LOCK_GUARD();\n", "    CPU_TIME_GUARD(cpu, CPU_TIME_DEVICE);\n    BQL_LOCK_GUARD();\n", 4)])

sub("accel/tcg/tcg-accel-ops-mttcg.c", [("""    tcg_cpu_init_cflags(cpu, current_machine->smp.max_cpus > 1);
""", """    tcg_cpu_init_cflags(cpu, current_machine->smp.max_cpus > 1);
    cpu_times_start();
""")])

sub("system/cpus.c", [("""    g_assert(!bql_locked());
    bql_lock_fn(&bql, file, line);
    set_bql_locked(true);
""", """    g_assert(!bql_locked());
    if (current_cpu) {
        CPU_TIME_GUARD(current_cpu, CPU_TIME_LOCK);
        bql_lock_fn(&bql, file, line);
    } else {
        bql_lock_fn(&bql, file, line);
    }
    set_bql_locked(true);
"""), ("""    static __thread int64_t limit = IDLE_POLL_MIN;
    int64_t start = 0;
    bool slept = false;

""", """    static __thread int64_t limit = IDLE_POLL_MIN;
    int64_t start = 0;
    bool slept = false;
    CPU_TIME_GUARD(cpu, cpu_thread_is_idle(cpu) ? CPU_TIME_IDLE : cpu->time_in);

""")])

# Does the main thread wait, or does it have work?
s = open(ROOT + "util/main-loop.c").read()
s, n = re.subn(r"\n    ((?:g_poll_)?ret = qemu_poll_ns\([^;]*;)\n", r"\n    uwp_main_busy = 0;\n    \1\n    uwp_main_busy = 1;\n", s)
if n != 2:
    sys.exit("times.py: the waits of the main loop: found %d" % n)
a = "static int os_host_main_loop_wait(int64_t timeout)\n"
i = s.index('#include "qemu/main-loop.h"\n') + len('#include "qemu/main-loop.h"\n')
s = s[:i] + "\nvolatile int uwp_main_busy;      /* see cpu_times_thread() */\n" + s[i:]
open(ROOT + "util/main-loop.c", "w").write(s)
print("times: util/main-loop.c OK")

# Pictures: Linux says that a part of the screen has changed.
sub("hw/display/virtio-gpu-virgl.c", [("static void virgl_cmd_resource_flush(VirtIOGPU *g,\n",
                                       "extern unsigned cpu_times_pictures;\n\nstatic void virgl_cmd_resource_flush(VirtIOGPU *g,\n")])
s = open(ROOT + "hw/display/virtio-gpu-virgl.c").read()
i = s.index("static void virgl_cmd_resource_flush(VirtIOGPU *g,\n")
j = s.index("    VIRTIO_GPU_FILL_CMD(", i)
s = s[:j] + "    cpu_times_pictures++;\n" + s[j:]
open(ROOT + "hw/display/virtio-gpu-virgl.c", "w").write(s)
s = open(ROOT + "hw/display/virtio-gpu.c").read()
a = "static void virtio_gpu_resource_flush(VirtIOGPU *g,\n"
if s.count(a) != 1:
    sys.exit("times.py: virtio_gpu_resource_flush() not found")
s = s.replace(a, "unsigned cpu_times_pictures;     /* see cpu_times_thread() */\n\n" + a)
j = s.index("    VIRTIO_GPU_FILL_CMD(", s.index(a))
s = s[:j] + "    cpu_times_pictures++;\n" + s[j:]
open(ROOT + "hw/display/virtio-gpu.c", "w").write(s)
print("times: pictures OK")

s = open(ROOT + "target/i386/tcg/system/excp_helper.c").read()
m = re.search(r"\nbool x86_cpu_tlb_fill\(CPUState \*cs, vaddr addr, int size,\n[^{]*\{\n", s)
if not m:
    sys.exit("times.py: x86_cpu_tlb_fill() not found")
# behind the declarations of the function
j = s.index("\n\n", m.end())
s = s[:j] + "\n    CPU_TIME_GUARD(cs, CPU_TIME_PAGES);" + s[j:]
for inc in ('#include "qemu/thread.h"\n', '#include "qemu/timer.h"\n', '#include "qemu/rcu.h"\n', '#include "system/runstate.h"\n'):
    if inc not in s:
        s = s.replace('#include "qemu/osdep.h"\n', '#include "qemu/osdep.h"\n' + inc, 1)
s += r"""
/*
 * What do the CPUs spend their time on?  A thread looks from time to time,
 * and writes one line per minute.
 */
extern volatile int uwp_main_busy;
extern unsigned cpu_times_pictures;

typedef struct CPUTimes {
    unsigned n[CPU_TIME_NUM], steps, main, pictures, blocks;
    int64_t clock;
} CPUTimes;

static bool cpu_times_quit;
static QemuThread cpu_times;

static void cpu_times_line(const char *what, const CPUTimes *a, const CPUTimes *b)
{
    unsigned n[CPU_TIME_NUM], busy = 0, steps = b->steps - a->steps;
    double secs = (b->clock - a->clock) / 1e9;

    for (int i = 0; i < CPU_TIME_NUM; i++) {
        n[i] = b->n[i] - a->n[i];
        busy += i == CPU_TIME_IDLE ? 0 : n[i];
    }
    if (!busy || !steps || secs <= 0) {
        return;
    }
#define PART(x) (unsigned)((100ull * n[CPU_TIME_##x] + busy / 2) / busy)
    fprintf(stderr, "time, %s: %.1f of %u CPUs busy (programs %u%%, Linux %u%%, new code %u%%, page tables %u%%, "
            "devices %u%%, waiting %u%%, rest %u%%), main thread %u%%, %.0f new blocks/s, %.1f pictures/s\n",
            what, (double)busy / steps, (busy + n[CPU_TIME_IDLE] + steps / 2) / steps,
            PART(GUEST), PART(KERNEL), PART(TRANSLATE), PART(PAGES), PART(DEVICE), PART(LOCK), PART(OTHER),
            (unsigned)(100ull * (b->main - a->main) / steps),
            (b->blocks - a->blocks) / secs, (b->pictures - a->pictures) / secs);
#undef PART
    fflush(stderr);
}

static void *cpu_times_thread(void *opaque)
{
    CPUTimes first = { .clock = get_clock() }, last = first, now = first;
    int minute = 0;

    rcu_register_thread();
    while (!qatomic_read(&cpu_times_quit)) {
        CPUState *cs;

        g_usleep(4000);
        now.blocks = 0;
        WITH_RCU_READ_LOCK_GUARD() {
            CPU_FOREACH(cs) {
                int what = qatomic_read(&cs->time_in);

                if (what == CPU_TIME_GUEST && !(cpu_env(cs)->hflags & HF_CPL_MASK)) {
                    what = CPU_TIME_KERNEL;
                }
                now.n[what]++;
                now.blocks += qatomic_read(&cs->time_blocks);
            }
        }
        now.steps++;
        now.main += uwp_main_busy != 0;
        now.pictures = qatomic_read(&cpu_times_pictures);
        now.clock = get_clock();
        if (now.clock - last.clock >= 60 * NANOSECONDS_PER_SECOND) {
            char what[24];

            snprintf(what, sizeof(what), "minute %d", ++minute);
            if (minute <= 120) {
                cpu_times_line(what, &last, &now);
            }
            last = now;
        }
    }
    cpu_times_line("all together", &first, &now);
    rcu_unregister_thread();
    return NULL;
}

static void cpu_times_exit(Notifier *n, void *data)
{
    if (!cpu_times_quit) {
        qatomic_set(&cpu_times_quit, true);
        qemu_thread_join(&cpu_times);
    }
}

void cpu_times_start(void)
{
    static Notifier notifier = { .notify = cpu_times_exit };
    static bool started;
    const char *e = getenv("UWP_TIMES");

    if (!started && !(e && *e == '0')) {
        started = true;
        qemu_register_shutdown_notifier(&notifier);
        qemu_thread_create(&cpu_times, "times", cpu_times_thread, NULL, QEMU_THREAD_JOINABLE);
    }
}
"""
open(ROOT + "target/i386/tcg/system/excp_helper.c", "w").write(s)
print("times: target/i386/tcg/system/excp_helper.c OK")
