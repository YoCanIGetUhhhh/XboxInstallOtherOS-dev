#!/usr/bin/env python3
"""reasons.py <qemu-src> (after irq.py): why does Linux work while a program runs?  One line per minute in the log.

The looks at the CPUs say that a game's own thread spends a third of its time in Linux, but not why.  Now each way from a
program into Linux is counted, with the time until the program goes on: interrupts, exceptions (14: a page is missing) and
calls, for programs with 32 and with 64 bits.  Time without work in between does not count.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("reasons.py: %s: expected 1 match, found %d for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("reasons: %s OK" % path)


sub("include/hw/core/cpu.h", [("""    uint8_t time_in;
""", """    uint8_t time_in;
    /* Why Linux works, see native/tcg/reasons.py: the number of the reason + 1, since when, and how long the CPU had nothing to do */
    uint16_t why;
    uint64_t why_start, why_idle;
"""), ("""void cpu_times_start(void);
""", """void cpu_times_start(void);

/* Reasons: 0 to 255 interrupts and exceptions, then the calls; the same again for programs with 64 bits */
#define CPU_WHY_CALLS   512
#define CPU_WHY_KINDS   (256 + CPU_WHY_CALLS)
typedef struct CPUWhy {
    uint32_t n;
    uint64_t ticks;
} CPUWhy;
#define CPU_WHY_CPUS    8
extern CPUWhy cpu_whys[CPU_WHY_CPUS][2 * CPU_WHY_KINDS];
void cpu_why_line(double secs);
""")])

sub("system/cpus.c", [("""    static __thread int64_t limit = IDLE_POLL_MIN;
    int64_t start = 0;
""", """    static __thread int64_t limit = IDLE_POLL_MIN;
    int64_t start = 0, why = cpu_get_host_ticks();
"""), ("""    if (cpu->quiet_sleeps) {
        qatomic_set(&cpu->quiet_sleeps, false);
        qatomic_set(&cpu->quiet_woken, cpu->quiet_woken + 1);
    }
""", """    if (cpu->quiet_sleeps) {
        qatomic_set(&cpu->quiet_sleeps, false);
        qatomic_set(&cpu->quiet_woken, cpu->quiet_woken + 1);
    }
    cpu->why_idle += cpu_get_host_ticks() - why;
""")])

s = open(ROOT + "target/i386/tcg/system/misc_helper.c").read()
old = "        cs->time_in = CPU_TIME_IDLE;\n        do {\n"
if s.count(old) != 1:
    sys.exit("reasons.py: helper_mwait")
s = s.replace(old, "        cs->time_in = CPU_TIME_IDLE;\n        cs->why_since = cpu_get_host_ticks();\n        do {\n")
i = s.index("    int64_t time = get_clock() - env->mwait_since;\n\n", s.index("\nvoid x86_mwait_end(CPUX86State *env)\n{")) + len("    int64_t time = get_clock() - env->mwait_since;\n\n")
s = s[:i] + "    if (env_cpu(env)->why_since) {\n        env_cpu(env)->why_idle += cpu_get_host_ticks() - env_cpu(env)->why_since;\n        env_cpu(env)->why_since = 0;\n    }\n" + s[i:]
old = "                cs->mwait_sleeps = true;\n"
if s.count(old) != 1:
    sys.exit("reasons.py: helper_mwait, sleep")
s = s.replace(old, "                cs->why_idle += cpu_get_host_ticks() - cs->why_since;\n                cs->why_since = 0;\n" + old)
open(ROOT + "target/i386/tcg/system/misc_helper.c", "w").write(s)
sub("include/hw/core/cpu.h", [("    uint64_t why_start, why_idle;\n", "    uint64_t why_start, why_idle, why_since;\n")])

WHY = """
#ifndef CONFIG_USER_ONLY
/* A program goes to Linux.  @reason: see CPU_WHY_KINDS */
static inline void why_enter(CPUX86State *env, unsigned reason)
{
    CPUState *cs = env_cpu(env);

    if ((env->hflags & (HF_CPL_MASK | HF_LMA_MASK)) == (3 | HF_LMA_MASK)) {
        cs->why = reason + (env->hflags & HF_CS64_MASK ? CPU_WHY_KINDS : 0) + 1;
        cs->why_idle = 0;
        cs->why_start = cpu_get_host_ticks();
    }
}

/* Linux goes back to a program (not always to the same one) */
static inline void why_leave(CPUX86State *env)
{
    CPUState *cs = env_cpu(env);

    if (cs->why && (env->hflags & HF_CPL_MASK) == 3 && cs->cpu_index < CPU_WHY_CPUS) {
        CPUWhy *w = &cpu_whys[cs->cpu_index][cs->why - 1];

        w->n++;
        w->ticks += cpu_get_host_ticks() - cs->why_start - cs->why_idle;
        cs->why = 0;
    }
}
#endif
"""
s = open(ROOT + "target/i386/tcg/helper-tcg.h").read()
i = s.rindex("#endif")
s = s[:i] + WHY.lstrip("\n") + "\n" + s[i:]
open(ROOT + "target/i386/tcg/helper-tcg.h", "w").write(s)
print("reasons: target/i386/tcg/helper-tcg.h OK")

s = open(ROOT + "target/i386/tcg/seg_helper.c").read()


def rep(old, new, count=1):
    global s
    if s.count(old) != count:
        sys.exit("reasons.py: seg_helper.c: expected %d, found %d for:\n%s" % (count, s.count(old), old))
    s = s.replace(old, new)


i = s.index("static void do_interrupt64(CPUX86State *env, int intno, int is_int,")
i = s.index("\n\n", s.index("\n{", i)) + 1          # behind the declarations
s = s[:i] + "#ifndef CONFIG_USER_ONLY\n    why_enter(env, is_int && intno == 0x80 ? 256 + MIN((uint32_t)env->regs[R_EAX], CPU_WHY_CALLS - 1) : intno & 255);\n#endif\n" + s[i:]
rep("""    if (env_cpu(env)->mwait_watch) {
        x86_mwait_look(env_cpu(env));
    }
""", """    why_leave(env);
    if (env_cpu(env)->mwait_watch) {
        x86_mwait_look(env_cpu(env));
    }
""", s.count("""    if (env_cpu(env)->mwait_watch) {
        x86_mwait_look(env_cpu(env));
    }
"""))
i = s.index("void helper_sysenter(CPUX86State *env)\n{\n") + len("void helper_sysenter(CPUX86State *env)\n{\n")
s = s[:i] + "#ifndef CONFIG_USER_ONLY\n    why_enter(env, 256 + MIN((uint32_t)env->regs[R_EAX], CPU_WHY_CALLS - 1));\n#endif\n" + s[i:]
open(ROOT + "target/i386/tcg/seg_helper.c", "w").write(s)
print("reasons: target/i386/tcg/seg_helper.c OK")

sub("target/i386/tcg/system/seg_helper.c", [("""void helper_syscall(CPUX86State *env, int next_eip_addend)
{
    int selector;

""", """void helper_syscall(CPUX86State *env, int next_eip_addend)
{
    int selector;

    why_enter(env, 256 + MIN((uint32_t)env->regs[R_EAX], CPU_WHY_CALLS - 1));
""")])

s = open(ROOT + "target/i386/tcg/system/excp_helper.c").read()
i = s.index("static void *cpu_times_thread(void *opaque)\n")
s = s[:i] + r'''CPUWhy cpu_whys[CPU_WHY_CPUS][2 * CPU_WHY_KINDS];

/* For the log: the reasons that took the most time, for programs with 32 and 64 bits; 100 % is one CPU */
void cpu_why_line(double secs)
{
    static CPUWhy last[2 * CPU_WHY_KINDS];
    static uint64_t ticks;
    static int64_t clock;
    uint64_t t = cpu_get_host_ticks();
    int64_t now = get_clock();
    double rate = clock ? (t - ticks) / ((now - clock) / 1e9) : 0;     /* ticks per second */

    for (int bits = 0; bits < 2; bits++) {
        CPUWhy sum[CPU_WHY_KINDS];
        uint64_t all = 0, n = 0;
        char s[700] = "";
        int pos = 0;

        for (int i = 0; i < CPU_WHY_KINDS; i++) {
            CPUWhy *l = &last[bits * CPU_WHY_KINDS + i];

            sum[i] = (CPUWhy) { 0 };
            for (int c = 0; c < CPU_WHY_CPUS; c++) {
                sum[i].n += qatomic_read(&cpu_whys[c][bits * CPU_WHY_KINDS + i].n);
                sum[i].ticks += qatomic_read(&cpu_whys[c][bits * CPU_WHY_KINDS + i].ticks);
            }
            CPUWhy was = *l;
            *l = sum[i];
            sum[i].n -= was.n;
            sum[i].ticks -= was.ticks;
            all += sum[i].ticks;
            n += sum[i].n;
        }
        if (!clock || !rate || secs <= 0 || all / rate / secs < 0.01) {
            continue;
        }
        for (int k = 0; k < 14 && pos < (int)sizeof(s) - 60; k++) {
            int best = 0;

            for (int i = 1; i < CPU_WHY_KINDS; i++) {
                best = sum[i].ticks > sum[best].ticks ? i : best;
            }
            if (!sum[best].n || sum[best].ticks / rate / secs < 0.001) {
                break;
            }
            pos += snprintf(s + pos, sizeof(s) - pos, "%s", pos ? ", " : "");
            if (best == 14) {
                pos += snprintf(s + pos, sizeof(s) - pos, "a page is missing");
            } else if (best == 0xec) {
                pos += snprintf(s + pos, sizeof(s) - pos, "timer");
            } else {
                pos += snprintf(s + pos, sizeof(s) - pos, best < 32 ? "exception %d" : best < 256 ? "interrupt %02x" : "call %d",
                                best < 256 ? best : best - 256);
            }
            pos += snprintf(s + pos, sizeof(s) - pos, " %.1f%% (%.0f/s)", 100 * sum[best].ticks / rate / secs, sum[best].n / secs);
            sum[best].ticks = 0;
        }
        fprintf(stderr, "time, why Linux works for programs with %d bits: %.1f%% (%.0f times/s): %s\n", bits ? 64 : 32,
                100 * all / rate / secs, n / secs, s);
    }
    ticks = t;
    clock = now;
}

''' + s[i:]
old = "                cpu_programs_line();\n"
if s.count(old) != 1:
    sys.exit("reasons.py: the minute")
s = s.replace(old, "                cpu_why_line((now.clock - last.clock) / 1e9);\n" + old)
old = """    while (!qatomic_read(&cpu_times_quit)) {
        CPUState *cs;
"""
if s.count(old) != 1:
    sys.exit("reasons.py: the thread")
s = s.replace(old, "    cpu_why_line(0);\n" + old)
open(ROOT + "target/i386/tcg/system/excp_helper.c", "w").write(s)
print("reasons: target/i386/tcg/system/excp_helper.c OK")
