#!/usr/bin/env python3
"""idle.py <qemu-src>: a virtual CPU without work looks around for some microseconds before its thread goes to sleep.

Programs that talk to each other (a browser has ten processes, the desktop as many) wait all the time for an answer that
comes at once.  For the host to stop a thread and to start it again takes longer than the answer.  As KVM does, the time
is adapted: it is 0 if the last pauses were long, so that an idle guest does not use the CPU.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("idle.py: %s: expected 1 match, found %d for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("idle: %s OK" % path)


sub("system/cpus.c", [("""void qemu_wait_io_event(CPUState *cpu)
{
    bool slept = false;

    while (cpu_thread_is_idle(cpu)) {
""", """/*
 * The longest time to wait for work without going to sleep: 0 if the host does
 * not have more CPUs than the guest.
 */
static int64_t idle_poll_max(void)
{
    static int64_t max = -1;

    if (max < 0) {
        CPUState *cpu;
        int n = 0;
        const char *e = getenv("QEMU_IDLE_POLL");      /* for tests, in us */

        CPU_FOREACH(cpu) {
            n++;
        }
        max = e ? atoi(e) * 1000 : g_get_num_processors() > n ? 200000 : 0;
    }
    return max;
}

/* Look for work.  Returns the start, for idle_poll_end(). */
static int64_t idle_poll(CPUState *cpu, int64_t limit)
{
    int64_t start = get_clock();

    if (limit) {
        bql_unlock();
        do {
            for (int i = 0; i < 8; i++) {
                cpu_relax();
            }
        } while (cpu_thread_is_idle(cpu) && get_clock() - start < limit);
        bql_lock();
    }
    return start;
}

/* As KVM: longer if that would have been enough, not at all if it is useless */
static int64_t idle_poll_end(int64_t start, int64_t limit)
{
    int64_t time = get_clock() - start, max = idle_poll_max();

    if (time <= limit) {
        return limit;
    }
    return time > max ? 0 : MIN(max, MAX(limit * 2, 20000));
}

void qemu_wait_io_event(CPUState *cpu)
{
    static __thread int64_t limit;
    int64_t start = 0;
    bool slept = false;

    if (cpu->halted && idle_poll_max() && cpu_thread_is_idle(cpu)) {
        start = idle_poll(cpu, limit);
    }
    while (cpu_thread_is_idle(cpu)) {
"""),
("""        qemu_cond_wait(cpu->halt_cond, &bql);
    }
    if (slept) {
""", """        qemu_cond_wait(cpu->halt_cond, &bql);
    }
    if (start) {
        limit = idle_poll_end(start, limit);
    }
    if (slept) {
"""),
])
