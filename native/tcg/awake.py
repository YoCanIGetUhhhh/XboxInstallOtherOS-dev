#!/usr/bin/env python3
"""awake.py <qemu-src> (after reasons.py): a virtual CPU without work stays awake longer if each one has a core of its own.

A game asks Wine's server 50 to 100 times for each picture, and its threads wait for each other as often.  Such a question takes
10 us if the other virtual CPU is awake, and 50 us and more if its thread has to be woken.  Up to now the threads looked around for
200 us at the most, but there are 500 us between two questions.  Now it is 2 ms, if the host has two logical processors for each
virtual CPU: the thread takes nothing away from others then.  (As before, that time only comes after pauses that were short.)
UWP_IDLE_MAX=n: the longest time in microseconds.

The log says how long it takes until a thread that slept runs again.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new, *want in pairs:
        n = s.count(old)
        if n != (want[0] if want else 1):
            sys.exit("awake.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("awake: %s OK" % path)


sub("include/hw/core/cpu.h", [("bool cpu_idle_poll_on(void);\n", """bool cpu_idle_poll_on(void);
/* The longest time that a CPU without work looks for some before its thread sleeps, in ns */
int64_t cpu_idle_poll_max(void);
/* For the log: a sleeping CPU was told to go on at this time (get_clock(), 0: not), how often that was so, how long it took */
void cpu_woken(CPUState *cpu);
void cpu_woken_line(void);
"""), ("""    uint8_t time_in;
""", """    uint8_t time_in;
    int64_t call_time;          /* see cpu_woken() */
""")])
sub("system/cpus.c", [("""/* Everybody who has work for this CPU calls cpu_exit(). */
static void idle_poll(""", """int64_t cpu_idle_poll_max(void)
{
    static int64_t most;

    if (!most) {
        const char *e = getenv("UWP_IDLE_MAX");
        CPUState *cpu;
        int n = 0;

        CPU_FOREACH(cpu) {
            n++;
        }
        most = e && *e ? MAX(atoi(e), 50) * SCALE_US : g_get_num_processors() >= 2 * n ? 2 * SCALE_MS : IDLE_POLL_MAX;
    }
    return most;
}

/* From being told to go on until the thread runs: how long that takes on this host */
static struct {
    unsigned n, us, longest;
} woken;

void cpu_woken(CPUState *cpu)
{
    int64_t since = qatomic_xchg(&cpu->call_time, 0);

    if (since) {
        unsigned us = MIN((get_clock() - since) / SCALE_US, 1000000);

        qatomic_inc(&woken.n);
        qatomic_add(&woken.us, us);
        if (us > qatomic_read(&woken.longest)) {
            qatomic_set(&woken.longest, us);
        }
    }
}

void cpu_woken_line(void)
{
    static int64_t then;
    int64_t now = get_clock();
    unsigned n = qatomic_xchg(&woken.n, 0), us = qatomic_xchg(&woken.us, 0), longest = qatomic_xchg(&woken.longest, 0);

    if (n && then) {
        fprintf(stderr, "time, a virtual CPU slept and was woken %.0f times/s: %.0f us until it went on, the longest %u us (it looks around for up to %d us before)\\n",
                n * 1e9 / (now - then), (double)us / n, longest, (int)(cpu_idle_poll_max() / SCALE_US));
    }
    then = now;
}

/* Everybody who has work for this CPU calls cpu_exit(). */
static void idle_poll("""), ("""        if (time > IDLE_POLL_MAX) {
            limit = IDLE_POLL_MIN;
        } else if (time > limit) {
            limit = MIN(2 * limit, IDLE_POLL_MAX);
        }
""", """        int64_t most = cpu_idle_poll_max();

        if (time > most) {
            limit = most > IDLE_POLL_MAX ? MAX(limit / 2, IDLE_POLL_MIN) : IDLE_POLL_MIN;
        } else if (time > limit) {
            limit = MIN(2 * limit, most);
        }
"""), ("""    cpu->why_idle += cpu_get_host_ticks() - why;
""", """    cpu->why_idle += cpu_get_host_ticks() - why;
    cpu_woken(cpu);
"""), ("""    smp_mb();
    if (qatomic_read(&cpu->quiet_sleeps)) {
""", """    smp_mb();
    if (qatomic_read(&cpu->quiet_sleeps)) {
        qatomic_cmpxchg(&cpu->call_time, 0, get_clock());
""", 2)])
sub("target/i386/tcg/system/misc_helper.c", [("""    if (time > MWAIT_POLL_MAX) {
        env->mwait_limit = MWAIT_POLL_MIN;
    } else if (time > env->mwait_limit) {
        env->mwait_limit = MIN(2 * env->mwait_limit, MWAIT_POLL_MAX);
    }
""", """    int64_t most = cpu_idle_poll_max();

    if (time > most) {
        env->mwait_limit = most > MWAIT_POLL_MAX ? MAX(env->mwait_limit / 2, MWAIT_POLL_MIN) : MWAIT_POLL_MIN;
    } else if (time > env->mwait_limit) {
        env->mwait_limit = MIN(2 * env->mwait_limit, most);
    }
"""), ("""        if (x86_mwait_woken(cpu_env(cs))) {
            bql_lock();
""", """        if (x86_mwait_woken(cpu_env(cs))) {
            qatomic_cmpxchg(&cs->call_time, 0, get_clock());
            bql_lock();
""")])
sub("target/i386/tcg/system/excp_helper.c", [("""                cpu_address_line();
""", """                cpu_woken_line();
                cpu_address_line();
""")])
