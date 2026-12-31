#!/usr/bin/env python3
"""irq.py <qemu-src> (after reach.py): interrupts of a virtual CPU without the lock of all devices.

Current Linux systems have 1000 timer interrupts per second for each busy CPU.  For each one a virtual CPU took the lock of
all devices five times and more: to look at the interrupt (twice), to take it, to say that it has ended, to set the timer
again.  The main thread and the other virtual CPUs wanted the same lock at the same time, and with a game a tenth of the time
of all CPUs was lost with waiting for it.

The interrupt controller of a CPU belongs to this CPU.  Others only add an interrupt (IRR, TMR) and tell it to look
(CPU_INTERRUPT_POLL); with atomic operations that needs no lock.  So this is done directly now:
 - a waiting interrupt is looked at and taken (x86_quiet_interrupt), also when the CPU leaves HLT;
 - the end of an interrupt (EOI), if no I/O APIC has to know it;
 - interrupts for other CPUs (ICR: fixed and lowest priority);
 - setting the timer (the QEMU timer has a lock of its own; here is one for the numbers of the APIC timer);
 - reading the registers.
An interrupt for a CPU that runs only stops its generated code, it does not go through its main loop any more.  A CPU that
sleeps is still woken with the lock (cpu_quiet_kick).  Everything else, for example the old interrupt controller during the
start, the VAPIC of old Windows systems and nested guests, takes the old way.  UWP_QUIET=0 switches it off.
In case an interrupt gets lost all the same, apic_quiet_look() finds it twice a second and says so in the log.
"""
import re
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new, *want in pairs:
        n = s.count(old)
        if n != (want[0] if want else 1):
            sys.exit("irq.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("irq: %s OK" % path)


# ---- interrupt_request is changed by several threads without a lock
for path in ("accel/tcg/cpu-exec.c", "target/i386/tcg/system/seg_helper.c", "target/i386/tcg/system/svm_helper.c", "hw/core/cpu-system.c"):
    s = open(ROOT + path).read()
    s, n = re.subn(r"(\w+)->interrupt_request &= ~(\([^)]*\)|\w+);", r"qatomic_and(&\1->interrupt_request, ~\2);", s)
    s, m = re.subn(r"(\w+)->interrupt_request \|= (\w+);", r"qatomic_or(&\1->interrupt_request, \2);", s)
    if not n + m:
        sys.exit("irq.py: %s: interrupt_request not found" % path)
    if '#include "qemu/atomic.h"\n' not in s:
        s = s.replace('#include "qemu/osdep.h"\n', '#include "qemu/osdep.h"\n#include "qemu/atomic.h"\n', 1)
    open(ROOT + path, "w").write(s)
    print("irq: %s: %d changes" % (path, n + m))
sub("accel/tcg/tcg-accel-ops.c", [("""    cpu->interrupt_request |= mask;
""", """    qatomic_or(&cpu->interrupt_request, mask);
""")])
sub("hw/core/cpu-common.c", [("""    bool need_lock = !bql_locked();

    if (need_lock) {
        bql_lock();
    }
    cpu->interrupt_request &= ~mask;
    if (need_lock) {
        bql_unlock();
    }
""", """    qatomic_and(&cpu->interrupt_request, ~mask);
""")])

# ---- a CPU that waits
sub("include/hw/core/cpu.h", [("""    bool mwait_watch;       /* another CPU sleeps in MWAIT: see x86_mwait_look() */
""", """    bool quiet_sleeps;      /* the thread sleeps, or is about to: see cpu_quiet_kick() */
    unsigned quiet_woken;   /* how many times it has slept */
    bool mwait_watch;       /* another CPU sleeps in MWAIT: see x86_mwait_look() */
"""), ("""void cpu_times_start(void);
""", """void cpu_times_start(void);
/* Something is in interrupt_request of this CPU.  Any thread, with or without the lock of all devices. */
void cpu_quiet_kick(CPUState *cpu);
""")])
sub("system/cpus.c", [("""            if (qatomic_read(&cpu->exit_request)) {
                break;
            }
            cpu_relax();
        }
    } while (!qatomic_read(&cpu->exit_request) && get_clock() - start < limit);
    bql_lock();
}
""", """            if (qatomic_read(&cpu->exit_request) || qatomic_read(&cpu->interrupt_request)) {
                break;
            }
            cpu_relax();
        }
    } while (!qatomic_read(&cpu->exit_request) && !qatomic_read(&cpu->interrupt_request) && get_clock() - start < limit);
    bql_lock();
}

void cpu_quiet_kick(CPUState *cpu)
{
    /* Generated code stops for this, and cpu_handle_interrupt() looks at interrupt_request. */
    qatomic_set(&cpu->neg.icount_decr.u16.high, -1);
    /* Pairs with qemu_wait_io_event(): that thread sees the interrupt, or this one sees that it sleeps. */
    smp_mb();
    if (qatomic_read(&cpu->quiet_sleeps)) {
        bool locked = bql_locked();

        if (!locked) {
            bql_lock();
        }
        qemu_cond_broadcast(cpu->halt_cond);
        if (!locked) {
            bql_unlock();
        }
    }
}
"""), ("""    while (cpu_thread_is_idle(cpu)) {
        uwp_bql_file = NULL;
""", """    while (cpu_thread_is_idle(cpu)) {
        if (!qatomic_read(&cpu->quiet_sleeps)) {
            /* Look once more, now that others see it. */
            qatomic_set_mb(&cpu->quiet_sleeps, true);
            continue;
        }
        uwp_bql_file = NULL;
"""), ("""    if (start) {
        int64_t time = get_clock() - start;
""", """    if (cpu->quiet_sleeps) {
        qatomic_set(&cpu->quiet_sleeps, false);
        qatomic_set(&cpu->quiet_woken, cpu->quiet_woken + 1);
    }
    if (start) {
        int64_t time = get_clock() - start;
""")])
sub("target/i386/cpu.c", [("""    return x86_cpu_pending_interrupt(cs, cs->interrupt_request) != 0 ||
""", """    return x86_cpu_pending_interrupt(cs, qatomic_read(&cs->interrupt_request)) != 0 ||
""")])
sub("target/i386/tcg/system/misc_helper.c", [("""                if (mwait_changed(line, env->mwait_copy) || qatomic_read(&cs->exit_request)) {
""", """                if (mwait_changed(line, env->mwait_copy) || qatomic_read(&cs->exit_request) ||
                    qatomic_read(&cs->interrupt_request)) {
""")])

# ---- the interrupt controller
sub("include/hw/i386/apic_internal.h", [("""    tab[i] |= mask;
""", """    /* irr and tmr are changed by all CPUs. */
    qatomic_or(&tab[i], mask);
"""), ("""    QEMUTimer *timer;
    int64_t timer_expiry;
""", """    QEMUTimer *timer;
    QemuMutex timer_lock;       /* for the numbers of the timer, see apic_quiet_write() */
    int64_t timer_expiry;
""")])
sub("include/hw/i386/apic.h", [("""void apic_poll_irq(DeviceState *d);
""", """void apic_poll_irq(DeviceState *d);
/* Without the lock of all devices, for the CPU itself: see the end of apic.c */
bool apic_quiet(DeviceState *d);
void apic_quiet_poll(DeviceState *d);
int apic_quiet_take(DeviceState *d);
""")])
sub("include/exec/memory.h", [("""    bool disable_reentrancy_guard;
""", """    bool disable_reentrancy_guard;
    /* Accesses of 4 bytes that need no lock: true if it is done.  NULL if there are none.  See hw/intc/apic.c */
    bool (*quiet_read)(void *opaque, hwaddr addr, uint32_t *val);
    bool (*quiet_write)(void *opaque, hwaddr addr, uint32_t val);
""")])
sub("hw/intc/apic.c", [("""static void apic_set_irq(APICCommonState *s, int vector_num, int trigger_mode);
""", """static bool quiet_on;
static void apic_set_irq(APICCommonState *s, int vector_num, int trigger_mode);
"""), ("""    tab[i] &= ~mask;
""", """    qatomic_and(&tab[i], ~mask);
"""), ("""    if (!qemu_cpu_is_self(cpu)) {
        cpu_interrupt(cpu, CPU_INTERRUPT_POLL);
""", """    if (!qemu_cpu_is_self(cpu)) {
        if (quiet_on) {
            qatomic_or(&cpu->interrupt_request, CPU_INTERRUPT_POLL);
            cpu_quiet_kick(cpu);
        } else {
            cpu_interrupt(cpu, CPU_INTERRUPT_POLL);
        }
    } else if (apic_quiet(dev)) {
        apic_quiet_poll(dev);
"""), ("""    apic_set_bit(s->irr, vector_num);
    if (trigger_mode)
        apic_set_bit(s->tmr, vector_num);
    else
        apic_reset_bit(s->tmr, vector_num);
""", """    /* First its kind: the CPU can take it as soon as it is in irr. */
    if (trigger_mode)
        apic_set_bit(s->tmr, vector_num);
    else
        apic_reset_bit(s->tmr, vector_num);
    apic_set_bit(s->irr, vector_num);
"""), ("""    APICCommonState *s = opaque;

    apic_local_deliver(s, APIC_LVT_TIMER);
    apic_timer_update(s, s->next_time);
}
""", """    APICCommonState *s = opaque;
    bool old;

    /* The CPU can set the timer at any time, also since this one has run out. */
    qemu_mutex_lock(&s->timer_lock);
    old = s->timer_expiry == -1 || timer_pending(s->timer);
    if (!old) {
        apic_timer_update(s, s->next_time);
    }
    qemu_mutex_unlock(&s->timer_lock);
    if (!old) {
        apic_local_deliver(s, APIC_LVT_TIMER);
    }
}
"""), ("""            if (n == APIC_LVT_TIMER) {
                apic_timer_update(s, qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL));
""", """            if (n == APIC_LVT_TIMER) {
                qemu_mutex_lock(&s->timer_lock);
                apic_timer_update(s, qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL));
                qemu_mutex_unlock(&s->timer_lock);
"""), ("""        s->initial_count = val;
        s->initial_count_load_time = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);
        apic_timer_update(s, s->initial_count_load_time);
        break;
""", """        apic_set_timer(s, val);
        break;
"""), ("""static int apic_register_read(int index, uint64_t *value)
{
""", """static void apic_set_timer(APICCommonState *s, uint32_t val)
{
    qemu_mutex_lock(&s->timer_lock);
    s->initial_count = val;
    s->initial_count_load_time = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);
    apic_timer_update(s, s->initial_count_load_time);
    qemu_mutex_unlock(&s->timer_lock);
}

static int apic_register_read(int index, uint64_t *value)
{
"""), ("""static void apic_pre_save(APICCommonState *s)
{
""", """/*
 * ---- Without the lock of all devices ----
 *
 * For the CPU itself, while it runs.  Other threads only change irr, tmr and CPUState.interrupt_request of this CPU, with
 * atomic operations: first tmr and irr, then CPU_INTERRUPT_POLL.  isr and the registers belong to the CPU.
 */
bool apic_quiet(DeviceState *dev)
{
    APICCommonState *s = (APICCommonState *)dev;

    /* Not if the old interrupt controller can reach this CPU directly (LINT0), and not with a VAPIC. */
    return quiet_on && s && !s->vapic_paddr && (s->spurious_vec & APIC_SV_ENABLE) &&
        (s->apicbase & MSR_IA32_APICBASE_ENABLE) && (s->lvt[APIC_LVT_LINT0] & APIC_LVT_MASKED);
}

/* The same as apic_poll_irq() */
void apic_quiet_poll(DeviceState *dev)
{
    APICCommonState *s = (APICCommonState *)dev;
    CPUState *cpu = CPU(s->cpu);

    if (apic_irq_pending(s) > 0) {
        qatomic_or(&cpu->interrupt_request, CPU_INTERRUPT_HARD);
        qatomic_set(&cpu->neg.icount_decr.u16.high, -1);
    } else if (qatomic_read(&cpu->interrupt_request) & CPU_INTERRUPT_HARD) {
        qatomic_and(&cpu->interrupt_request, ~CPU_INTERRUPT_HARD);
    }
}

/* The CPU takes an interrupt: its number, or 0 if there is none any more. */
int apic_quiet_take(DeviceState *dev)
{
    APICCommonState *s = (APICCommonState *)dev;
    int intno = apic_irq_pending(s);

    if (intno > 0) {
        apic_reset_bit(s->irr, intno);
        apic_set_bit(s->isr, intno);
    }
    apic_quiet_poll(dev);
    return MAX(intno, 0);
}

static bool apic_quiet_send(APICCommonState *s, uint32_t val)
{
    uint32_t to[8] = { 0 }, dest = (s->icr[1] >> 24) & 0xff;
    int mode = (val >> 8) & 7, vector = val & 0xff, trigger = (val >> 15) & 1;
    bool only_one = mode == APIC_DM_LOWPRI;
    APICCommonState *a;

    if ((mode != APIC_DM_FIXED && !only_one) || max_apic_words > ARRAY_SIZE(to)) {
        return false;
    }
    switch ((val >> 18) & 3) {
    case 0:
        apic_get_delivery_bitmask(to, dest, (val >> 11) & 1);
        break;
    case 1:
        apic_set_bit(to, s->initial_apic_id);
        break;
    case 2:
        memset(to, 0xff, sizeof(to));
        break;
    case 3:
        memset(to, 0xff, sizeof(to));
        apic_reset_bit(to, s->initial_apic_id);
        break;
    }
    foreach_apic(a, to, if (a->vapic_paddr) { return false; });
    s->icr[0] = val;
    foreach_apic(a, to, apic_set_irq(a, vector, trigger); if (only_one) { return true; });
    return true;
}

static bool apic_quiet_write(void *opaque, hwaddr addr, uint32_t val)
{
    DeviceState *dev = cpu_get_current_apic();
    APICCommonState *s = (APICCommonState *)dev;
    int isrv;

    if (!apic_quiet(dev) || is_x2apic_mode(dev)) {
        return false;
    }
    switch (addr) {
    case 0x0b0: /* EOI */
        isrv = get_highest_priority_int(s->isr);
        if (isrv >= 0) {
            if (!(s->spurious_vec & APIC_SV_DIRECTED_IO) && apic_get_bit(s->tmr, isrv)) {
                return false;
            }
            apic_reset_bit(s->isr, isrv);
            apic_quiet_poll(dev);
        }
        return true;
    case 0x300:
        return apic_quiet_send(s, val);
    case 0x310:
        s->icr[1] = val;
        return true;
    case 0x380:
        apic_set_timer(s, val);
        return true;
    default:
        return false;
    }
}

static bool apic_quiet_read(void *opaque, hwaddr addr, uint32_t *val)
{
    DeviceState *dev = cpu_get_current_apic();
    uint64_t v = 0;

    if (!apic_quiet(dev) || (addr & 15)) {
        return false;
    }
    switch (addr) {
    case 0x020:
    case 0x030:
    case 0x0f0 ... 0x270:
    case 0x300 ... 0x390:
        apic_register_read(addr >> 4, &v);
        *val = v;
        return true;
    default:
        return false;
    }
}

/* Twice a second: does a CPU sleep although an interrupt waits for it, and did it at the last look?  With the lock of all devices. */
static QEMUTimer *quiet_timer;

static void apic_quiet_look(void *opaque)
{
    static struct { bool stuck; unsigned woken; } last[256];
    static unsigned count;

    for (int i = 0; i < MIN(max_apics, ARRAY_SIZE(last)); i++) {
        APICCommonState *s = local_apics[i];
        CPUState *cpu = s ? CPU(s->cpu) : NULL;
        bool stuck = false;
        unsigned woken = 0;

        if (cpu && runstate_is_running() && qatomic_read(&cpu->quiet_sleeps) && cpu->halted && !cpu->stopped &&
            apic_quiet((DeviceState *)s)) {
            uint32_t r = qatomic_read(&cpu->interrupt_request);

            woken = qatomic_read(&cpu->quiet_woken);
            stuck = (r & CPU_INTERRUPT_POLL) || (!(r & CPU_INTERRUPT_HARD) && apic_irq_pending(s) > 0);
            if (stuck && last[i].stuck && last[i].woken == woken) {
                if (++count <= 20 || !(count & (count - 1))) {
                    warn_report("CPU %d slept although interrupt 0x%x was waiting (0x%x), number %u", cpu->cpu_index,
                                apic_irq_pending(s), r, count);
                }
                qatomic_or(&cpu->interrupt_request, CPU_INTERRUPT_POLL);
                cpu_quiet_kick(cpu);
            }
        }
        last[i].stuck = stuck;
        last[i].woken = woken;
    }
    timer_mod(quiet_timer, qemu_clock_get_ms(QEMU_CLOCK_REALTIME) + 500);
}

static void apic_pre_save(APICCommonState *s)
{
"""), ("""    s->io_memory.disable_reentrancy_guard = true;
""", """    s->io_memory.disable_reentrancy_guard = true;

    if (tcg_enabled() && qemu_tcg_mttcg_enabled()) {
        const char *e = getenv("UWP_QUIET");

        quiet_on = !(e && *e == '0');
        s->io_memory.quiet_read = apic_quiet_read;
        s->io_memory.quiet_write = apic_quiet_write;
    }
    qemu_mutex_init(&s->timer_lock);
"""), ("""    local_apics[s->initial_apic_id] = s;
""", """    local_apics[s->initial_apic_id] = s;
    if (quiet_on && !quiet_timer) {
        quiet_timer = timer_new_ms(QEMU_CLOCK_REALTIME, apic_quiet_look, NULL);
        timer_mod(quiet_timer, qemu_clock_get_ms(QEMU_CLOCK_REALTIME) + 500);
    }
"""), ("""    timer_free(s->timer);
    local_apics[s->initial_apic_id] = NULL;
""", """    timer_free(s->timer);
    qemu_mutex_destroy(&s->timer_lock);
    local_apics[s->initial_apic_id] = NULL;
""")])
s = open(ROOT + "hw/intc/apic.c").read()
for inc in ('#include "system/tcg.h"\n', '#include "system/runstate.h"\n', '#include "qemu/error-report.h"\n', '#include "hw/core/cpu.h"\n', '#include "qemu/atomic.h"\n'):
    if inc not in s:
        s = s.replace('#include "qemu/osdep.h"\n', '#include "qemu/osdep.h"\n' + inc, 1)
open(ROOT + "hw/intc/apic.c", "w").write(s)

# ---- accesses to it
sub("accel/tcg/cputlb.c", [("""    tcg_debug_assert(size > 0 && size <= 8);

    attrs = full->attrs;
    section = io_prepare(&mr_offset, cpu, full->xlat_section, attrs, addr, ra);
    mr = section->mr;

    CPU_FPU_GUARD(cpu);
    CPU_TIME_GUARD(cpu, CPU_TIME_DEVICE);
    BQL_LOCK_GUARD();
    return int_ld_mmio_beN(cpu, full, ret_be, addr, size, mmu_idx,
                           type, ra, mr, mr_offset);
""", """    tcg_debug_assert(size > 0 && size <= 8);

    attrs = full->attrs;
    mr = iotlb_to_section(cpu, full->xlat_section, attrs)->mr;
    if (mr->quiet_read && size == 4 && !(addr & 3)) {
        uint32_t val;

        if (mr->quiet_read(mr->opaque, (full->xlat_section & TARGET_PAGE_MASK) + addr, &val)) {
            return (ret_be << 32) | bswap32(val);
        }
    }
    section = io_prepare(&mr_offset, cpu, full->xlat_section, attrs, addr, ra);
    mr = section->mr;

    CPU_FPU_GUARD(cpu);
    CPU_TIME_GUARD(cpu, CPU_TIME_DEVICE);
    BQL_LOCK_GUARD();
    return int_ld_mmio_beN(cpu, full, ret_be, addr, size, mmu_idx,
                           type, ra, mr, mr_offset);
"""), ("""    tcg_debug_assert(size > 0 && size <= 8);

    attrs = full->attrs;
    section = io_prepare(&mr_offset, cpu, full->xlat_section, attrs, addr, ra);
    mr = section->mr;

    CPU_FPU_GUARD(cpu);
    CPU_TIME_GUARD(cpu, CPU_TIME_DEVICE);
    BQL_LOCK_GUARD();
    return int_st_mmio_leN(cpu, full, val_le, addr, size, mmu_idx,
                           ra, mr, mr_offset);
""", """    tcg_debug_assert(size > 0 && size <= 8);

    attrs = full->attrs;
    mr = iotlb_to_section(cpu, full->xlat_section, attrs)->mr;
    if (mr->quiet_write && size == 4 && !(addr & 3) &&
        mr->quiet_write(mr->opaque, (full->xlat_section & TARGET_PAGE_MASK) + addr, val_le)) {
        return 0;
    }
    section = io_prepare(&mr_offset, cpu, full->xlat_section, attrs, addr, ra);
    mr = section->mr;

    CPU_FPU_GUARD(cpu);
    CPU_TIME_GUARD(cpu, CPU_TIME_DEVICE);
    BQL_LOCK_GUARD();
    return int_st_mmio_leN(cpu, full, val_le, addr, size, mmu_idx,
                           ra, mr, mr_offset);
""")])

# ---- a waiting interrupt
sub("target/i386/cpu.h", [("""bool x86_mwait_woken(CPUX86State *env);
""", """bool x86_mwait_woken(CPUX86State *env);
bool x86_quiet_interrupt(CPUState *cs, bool *taken);
""")])
sub("target/i386/tcg/system/seg_helper.c", [("""    if (cpu->interrupt_request & CPU_INTERRUPT_POLL) {
        bql_lock();
        apic_poll_irq(x86_cpu->apic_state);
        cpu_reset_interrupt(cpu, CPU_INTERRUPT_POLL);
        bql_unlock();
    }
""", """    if (qatomic_read(&cpu->interrupt_request) & CPU_INTERRUPT_POLL) {
        /* In this order: a new interrupt can come at any time. */
        qatomic_and(&cpu->interrupt_request, ~CPU_INTERRUPT_POLL);
        if (apic_quiet(x86_cpu->apic_state)) {
            apic_quiet_poll(x86_cpu->apic_state);
        } else {
            bql_lock();
            apic_poll_irq(x86_cpu->apic_state);
            bql_unlock();
        }
    }
"""), ("""bool x86_cpu_exec_interrupt(CPUState *cs, int interrupt_request)
{
""", """/*
 * The usual interrupts, those of the local APIC, without the lock of all devices.  False: it is something else.
 * @taken: the CPU goes on somewhere else.
 */
bool x86_quiet_interrupt(CPUState *cs, bool *taken)
{
    CPUX86State *env = cpu_env(cs);
    DeviceState *apic = env_archcpu(env)->apic_state;
    uint32_t r = qatomic_read(&cs->interrupt_request);

    if ((r & ~(CPU_INTERRUPT_POLL | CPU_INTERRUPT_HARD)) || (env->hflags & HF_GUEST_MASK) ||
        (env->hflags2 & HF2_VINTR_MASK) || unlikely(cs->singlestep_enabled) || !apic_quiet(apic)) {
        return false;
    }
    if (r & CPU_INTERRUPT_POLL) {
        qatomic_and(&cs->interrupt_request, ~CPU_INTERRUPT_POLL);
        apic_quiet_poll(apic);
        r = qatomic_read(&cs->interrupt_request);
    }
    if (x86_cpu_pending_interrupt(cs, r & CPU_INTERRUPT_HARD)) {
        int intno = apic_quiet_take(apic);

        if (intno) {
            *taken = true;
            do_interrupt_x86_hardirq(env, intno, 1);
        }
    }
    return true;
}

bool x86_cpu_exec_interrupt(CPUState *cs, int interrupt_request)
{
""")])
sub("accel/tcg/cpu-exec.c", [("""    if (unlikely(qatomic_read(&cpu->interrupt_request))) {
        int interrupt_request;
        bql_lock();
""", """    if (unlikely(qatomic_read(&cpu->interrupt_request))) {
        int interrupt_request;
#if !defined(CONFIG_USER_ONLY) && defined(TARGET_I386)
        bool taken = false;

        if (likely(replay_mode == REPLAY_MODE_NONE) && x86_quiet_interrupt(cpu, &taken)) {
            if (taken) {
                cpu->exception_index = -1;
                *last_tb = NULL;
            }
            goto done;
        }
#endif
        bql_lock();
"""), ("""        /* If we exit via cpu_loop_exit/longjmp it is reset in cpu_exec */
        bql_unlock();
    }
""", """        /* If we exit via cpu_loop_exit/longjmp it is reset in cpu_exec */
        bql_unlock();
    }
#if !defined(CONFIG_USER_ONLY) && defined(TARGET_I386)
 done:
#endif
""")])
