#!/usr/bin/env python3
"""tick.py <qemu-src> (after reasons.py): a CPU that is busy with a program gets the tick of Linux only every 4 ms, or every 2.

Linux 7 of Ubuntu and Mint wakes each busy CPU 1000 times per second (Debian: 250 times).  Such a tick is short on a real
processor, but here it is a few thousand blocks which are not in the caches any more, 1000 times per second.  Linux copes
with ticks that come late, as in each virtual PC.

A tick is known by three things: Linux sets the timer (once, not again and again), it does so while it handles the
interrupt of this timer that came in the middle of a program, and the time is about 1 ms from now.  Everything
else comes at its time, and as soon as the CPU has nothing to do, a tick that was put off does, too.

Every 4 ms while another CPU has nothing to do: that one takes whatever wakes up.  If all are busy, a program that sleeps for
1 ms would sleep for 4 ms, because Linux only looks at the next tick whether it has to go on.  Then it is every 2 ms: a
program may work for 1.4 ms before it is the turn of the next one, and with a tick each millisecond that is after 2 ms, too.
(On the Xbox such a tick takes 60 to 70 us in the middle of a game: 13 % of a CPU in Skyrim.)

The ticks are whole milliseconds apart, so a timer that is not in step with them belongs to a program and comes at its time.

UWP_TICK=n in the environment: every n ms, 0 or 1: off.  UWP_TICK_BUSY=n: the same if all are busy.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("tick.py: %s: expected 1 match, found %d for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("tick: %s OK" % path)


sub("include/hw/core/cpu.h", [("""    uint8_t time_in;
""", """    uint8_t time_in;
    bool tick_late;             /* the next tick of Linux was put off, see apic_tick() */
""")])
sub("include/hw/i386/apic_internal.h", [("""    QemuMutex timer_lock;       /* for the numbers of the timer, see apic_quiet_write() */
""", """    QemuMutex timer_lock;       /* for the numbers of the timer, see apic_quiet_write() */
    int tick_step, tick_other;  /* see tick_in_step() */
""")])
sub("include/hw/i386/apic.h", [("""void apic_quiet_poll(DeviceState *d);
""", """void apic_quiet_poll(DeviceState *d);
/* This CPU has nothing to do any more: a tick that was put off comes at its time */
void apic_tick_now(DeviceState *d);
""")])
sub("hw/intc/apic.c", [("""static void apic_set_timer(APICCommonState *s, uint32_t val)
{
    qemu_mutex_lock(&s->timer_lock);
    s->initial_count = val;
    s->initial_count_load_time = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);
    apic_timer_update(s, s->initial_count_load_time);
    qemu_mutex_unlock(&s->timer_lock);
}
""", """#define TICK_VECTOR     0xec    /* of Linux: LOCAL_TIMER_VECTOR */

static bool tick_near(int a, int b)
{
    int d = abs(a - b);

    return MIN(d, SCALE_MS - d) < 40 * SCALE_US;
}

/* Is the timer in step with the ticks before?  A new step counts from the second time on. */
static bool tick_in_step(APICCommonState *s)
{
    int step = s->next_time % SCALE_MS;
    bool twice = tick_near(step, s->tick_other);

    if (!tick_near(step, s->tick_step) && !twice) {
        s->tick_other = step;
        return false;
    }
    s->tick_step = s->tick_other = step;
    return true;
}

/* Is this the next tick of a CPU that works for a program?  Then it does not come after 1 ms, see native/tcg/tick.py */
static void apic_tick(APICCommonState *s, int64_t now)
{
    static int every = -1, busy;
    CPUState *cs = CPU(s->cpu), *other;
    int64_t left = s->next_time - now;
    bool idle = false;

    if (every < 0) {
        const char *e = getenv("UWP_TICK"), *b = getenv("UWP_TICK_BUSY");

        busy = b ? CLAMP(atoi(b), 1, 10) : 2;
        every = e ? CLAMP(atoi(e), 0, 10) : 4;
    }
    cs->tick_late = false;
    if (every > 1 && cs->why && (cs->why - 1) % CPU_WHY_KINDS == TICK_VECTOR && s->timer_expiry != -1 &&
        !(s->lvt[APIC_LVT_TIMER] & APIC_LVT_TIMER_PERIODIC) && left > 600 * SCALE_US && left < 1100 * SCALE_US && tick_in_step(s)) {
        int ms;

        CPU_FOREACH(other) {
            idle |= other != cs && (qatomic_read(&other->halted) || qatomic_read(&other->time_in) == CPU_TIME_IDLE);
        }
        ms = idle ? every : MIN(busy, every);
        if (ms > 1) {
            timer_mod(s->timer, s->next_time + (ms - 1) * SCALE_MS);
            cs->tick_late = true;
        }
    }
}

void apic_tick_now(DeviceState *d)
{
    APICCommonState *s = APIC(d);
    CPUState *cs = CPU(s->cpu);

    qemu_mutex_lock(&s->timer_lock);
    if (cs->tick_late) {
        cs->tick_late = false;
        if (s->timer_expiry != -1 && timer_pending(s->timer)) {
            timer_mod(s->timer, s->timer_expiry);
        }
    }
    qemu_mutex_unlock(&s->timer_lock);
}

static void apic_set_timer(APICCommonState *s, uint32_t val)
{
    qemu_mutex_lock(&s->timer_lock);
    s->initial_count = val;
    s->initial_count_load_time = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);
    apic_timer_update(s, s->initial_count_load_time);
    apic_tick(s, s->initial_count_load_time);
    qemu_mutex_unlock(&s->timer_lock);
}
""")])
sub("target/i386/tcg/system/misc_helper.c", [("""    do_end_instruction(env);
    if (cs->mwait_watch) {
        x86_mwait_look(cs);
    }
    cs->halted = 1;
""", """    do_end_instruction(env);
    if (cs->tick_late) {
        apic_tick_now(env_archcpu(env)->apic_state);
    }
    if (cs->mwait_watch) {
        x86_mwait_look(cs);
    }
    cs->halted = 1;
"""), ("""    do_end_instruction(env);
    if (cs->mwait_watch) {
        x86_mwait_look(cs);
    }
    env->mwait_line = NULL;
""", """    do_end_instruction(env);
    if (cs->tick_late) {
        apic_tick_now(env_archcpu(env)->apic_state);
    }
    if (cs->mwait_watch) {
        x86_mwait_look(cs);
    }
    env->mwait_line = NULL;
""")])
s = open(ROOT + "target/i386/tcg/system/misc_helper.c").read()
if "hw/i386/apic.h" not in s:
    s = s.replace('#include "cpu.h"\n', '#include "cpu.h"\n#include "hw/i386/apic.h"\n', 1)
    open(ROOT + "target/i386/tcg/system/misc_helper.c", "w").write(s)
