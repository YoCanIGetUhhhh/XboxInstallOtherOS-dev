#!/usr/bin/env python3
"""windows.py <qemu-src> (after stands.py): Windows as the system in the virtual PC.

1. Windows changes the interrupt level of a CPU (CR8) at each of its locks, hundreds of thousands of times per second.  Each
   time QEMU took the lock of all devices and went back to its main loop.  Now the local APIC of the CPU does it alone, and
   the next block of code follows directly if no interrupt waits.
2. With UWP_WINDOWS=1 (the app sets it for a machine for Windows) the virtual PC says that it is one, in the way that Windows
   knows from Hyper-V.  Windows does not end everything then because an interrupt came late ("relaxed timing"), and it tells the
   virtual PC with which error it has stopped.  The log has the error and the drivers that were at work.
3. If a CPU does not leave a high level for 5 s, the log says in which driver it is.  (After 20 s Windows would stop with
   DPC_WATCHDOG_VIOLATION.)

UWP_WINDOWS=1 also switches 2 and 3 on in a test; UWP_LEVEL=0 switches 1 off.
"""
import os
import sys

ROOT = sys.argv[1].rstrip("/") + "/"
HERE = os.path.dirname(os.path.abspath(__file__))


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new, *want in pairs:
        n = s.count(old)
        if n != (want[0] if want else 1):
            sys.exit("windows.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("windows: %s OK" % path)


# ---- 1. the interrupt level
sub("include/hw/i386/apic.h", [("""int apic_quiet_take(DeviceState *d);
""", """int apic_quiet_take(DeviceState *d);
bool apic_quiet_tpr(DeviceState *d, uint8_t val);
""")])
sub("hw/intc/apic.c", [("""static bool apic_quiet_send(APICCommonState *s, uint32_t val)
{
""", """/* The CPU sets its interrupt level (CR8).  False: not here. */
bool apic_quiet_tpr(DeviceState *dev, uint8_t val)
{
    APICCommonState *s = (APICCommonState *)dev;
    uint8_t old;

    if (!apic_quiet(dev)) {
        return false;
    }
    old = s->tpr;
    s->tpr = val << 4;
    /* A higher level can only hold back an interrupt that was on its way to the CPU. */
    if (s->tpr < old || (qatomic_read(&CPU(s->cpu)->interrupt_request) & CPU_INTERRUPT_HARD)) {
        apic_quiet_poll(dev);
    }
    return true;
}

static bool apic_quiet_send(APICCommonState *s, uint32_t val)
{
""")])
sub("include/hw/core/cpu.h", [("""    uint8_t time_in;
""", """    uint8_t time_in;
    unsigned level_low;         /* how often the CPU went below the level of Windows' DPCs: see windows.c.inc */
""")])
sub("target/i386/helper.h", [("""DEF_HELPER_FLAGS_3(write_crN, TCG_CALL_NO_RWG, void, env, int, tl)
""", """DEF_HELPER_FLAGS_3(write_crN, TCG_CALL_NO_RWG, void, env, int, tl)
DEF_HELPER_FLAGS_2(write_cr8, TCG_CALL_NO_RWG, void, env, tl)
""")])
sub("target/i386/tcg/system/misc_helper.c", [("""void helper_wrmsr(CPUX86State *env)
{
    uint64_t val;
""", """void helper_write_cr8(CPUX86State *env, target_ulong val)
{
    static int on = -1;

    if (unlikely(on < 0)) {
        const char *e = getenv("UWP_LEVEL");

        on = !(e && *e == '0');
    }
    if ((val & 15) < 2) {
        qatomic_set(&env_cpu(env)->level_low, env_cpu(env)->level_low + 1);
    }
    if (likely(on && !(env->hflags2 & HF2_VINTR_MASK) && !(env->int_ctl & V_IRQ_MASK)) &&
        apic_quiet_tpr(env_archcpu(env)->apic_state, val)) {
        env->int_ctl = (env->int_ctl & ~V_TPR_MASK) | (val & V_TPR_MASK);
        return;
    }
    helper_write_crN(env, 8, val);
}

/*
 * ---- What Windows knows from Hyper-V ----
 *
 * Only a few things: who the system is, a page with the code for calls to the virtual PC (each call says that it is not known),
 * the number of the CPU, and the five numbers of a blue screen.
 */
static uint64_t win_os, win_calls, win_error[5];

static bool windows_wrmsr(CPUX86State *env, uint32_t reg, uint64_t val)
{
    static const uint8_t code[] = { 0xb8, 2, 0, 0, 0, 0x31, 0xd2, 0xc3 };     /* mov eax,2; xor edx,edx; ret */

    switch (reg) {
    case 0x40000000:            /* HV_X64_MSR_GUEST_OS_ID */
        win_os = val;
        return true;
    case 0x40000001:            /* HV_X64_MSR_HYPERCALL */
        win_calls = val;
        if ((val & 1) && win_os) {
            address_space_write(&address_space_memory, val & ~0xfffull, MEMTXATTRS_UNSPECIFIED, code, sizeof(code));
        }
        return true;
    case 0x40000100 ... 0x40000104:     /* HV_X64_MSR_CRASH_P0 ... P4 */
        win_error[reg - 0x40000100] = val;
        return true;
    case 0x40000105:            /* HV_X64_MSR_CRASH_CTL */
        if (val >> 63) {
            x86_windows_stopped(env, win_error);
        }
        return true;
    default:
        return reg >= 0x40000000 && reg <= 0x400001ff;
    }
}

static bool windows_rdmsr(CPUX86State *env, uint32_t reg, uint64_t *val)
{
    switch (reg) {
    case 0x40000000:
        *val = win_os;
        return true;
    case 0x40000001:
        *val = win_calls;
        return true;
    case 0x40000002:            /* HV_X64_MSR_VP_INDEX */
        *val = env_cpu(env)->cpu_index;
        return true;
    case 0x40000100 ... 0x40000104:
        *val = win_error[reg - 0x40000100];
        return true;
    case 0x40000105:
        *val = 1ull << 63;
        return true;
    default:
        *val = 0;
        return reg >= 0x40000000 && reg <= 0x400001ff;
    }
}

void helper_wrmsr(CPUX86State *env)
{
    uint64_t val;
"""), ("""        ((uint64_t)((uint32_t)env->regs[R_EDX]) << 32);

    switch ((uint32_t)env->regs[R_ECX]) {
""", """        ((uint64_t)((uint32_t)env->regs[R_EDX]) << 32);

    if (x86_for_windows() && windows_wrmsr(env, env->regs[R_ECX], val)) {
        return;
    }
    switch ((uint32_t)env->regs[R_ECX]) {
"""), ("""    cpu_svm_check_intercept_param(env, SVM_EXIT_MSR, 0, GETPC());

    switch ((uint32_t)env->regs[R_ECX]) {
""", """    cpu_svm_check_intercept_param(env, SVM_EXIT_MSR, 0, GETPC());

    if (x86_for_windows() && windows_rdmsr(env, env->regs[R_ECX], &val)) {
        env->regs[R_EAX] = (uint32_t)val;
        env->regs[R_EDX] = (uint32_t)(val >> 32);
        return;
    }
    switch ((uint32_t)env->regs[R_ECX]) {
""")])
sub("target/i386/tcg/translate.c", [("""    bool eip_page_only;    /* see gen_pcrel_tl() */
""", """    bool eip_page_only;    /* see gen_pcrel_tl() */
    bool irq_check;        /* an interrupt can come before the next block: look for it */
"""), ("""    dc->eip_page_only = gen_eip_page_only(dc);
""", """    dc->eip_page_only = gen_eip_page_only(dc);
    dc->irq_check = false;
"""), ("""        if (new_pc <= s->base.pc_next) {
            /* This can be a loop: look for exit requests. */
""", """        if (s->irq_check || new_pc <= s->base.pc_next) {
            /* This can be a loop: look for exit requests. */
"""), ("""STUB_HELPER(write_crN, TCGv_env env, TCGv_i32 reg, TCGv val)
""", """STUB_HELPER(write_crN, TCGv_env env, TCGv_i32 reg, TCGv val)
STUB_HELPER(write_cr8, TCGv_env env, TCGv val)
"""), ("""static void gen_exception_gpf(DisasContext *s);

/* i386 shift ops */
""", """static void gen_exception_gpf(DisasContext *s);
static void gen_eob_ac(DisasContext *s);
static bool gen_eip_page_only(DisasContext *s);

/* i386 shift ops */
""")])
sub("target/i386/tcg/emit.c.inc", [("""        if (op->n == 8) {
            translator_io_start(&s->base);
        }
        gen_helper_write_crN(tcg_env, tcg_constant_i32(op->n), v);
""", """        if (op->n == 8) {
            translator_io_start(&s->base);
            gen_helper_write_cr8(tcg_env, v);
            if (gen_eip_page_only(s) && !(tb_cflags(s->base.tb) & CF_NOIRQ)) {
                gen_eob_ac(s);
                s->irq_check = s->base.is_jmp == DISAS_TOO_MANY;
            } else {
                s->base.is_jmp = DISAS_EOB_NEXT;
            }
            break;
        }
        gen_helper_write_crN(tcg_env, tcg_constant_i32(op->n), v);
""")])

# ---- 2. a virtual PC as Windows knows it
sub("target/i386/cpu.h", [("""bool x86_quiet_interrupt(CPUState *cs, bool *taken);
""", """bool x86_quiet_interrupt(CPUState *cs, bool *taken);
/* This machine is for Windows: see native/tcg/windows.py */
bool x86_for_windows(void);
void x86_windows_stopped(CPUX86State *env, const uint64_t error[5]);
""")])
sub("target/i386/cpu.c", [("""void cpu_x86_cpuid(CPUX86State *env, uint32_t index, uint32_t count,
                   uint32_t *eax, uint32_t *ebx,
                   uint32_t *ecx, uint32_t *edx)
{
""", """bool x86_for_windows(void)
{
    static int on = -1;

    if (unlikely(on < 0)) {
        const char *e = getenv("UWP_WINDOWS");

        on = e && *e == '1';
    }
    return on;
}

void cpu_x86_cpuid(CPUX86State *env, uint32_t index, uint32_t count,
                   uint32_t *eax, uint32_t *ebx,
                   uint32_t *ecx, uint32_t *edx)
{
"""), ("""    } else if (index >= 0x40000000) {
        limit = 0x40000001;
""", """    } else if (index >= 0x40000000 && index <= 0x40000005 && x86_for_windows()) {
        /* As "-cpu ...,hv_relaxed,hv_crash,hv_vpindex" with KVM */
        static const uint32_t say[6][4] = {
            { 0x40000005, 0x7263694d, 0x666f736f, 0x76482074 },     /* "Microsoft Hv" */
            { 0x31237648, 0, 0, 0 },                                /* "Hv#1" */
            { 0x3839, 0x000a0000, 0, 0 },                           /* the version */
            { 1 << 5 | 1 << 6, 0, 0, 1 << 10 },                     /* there are: calls, numbers of CPUs, numbers of a blue screen */
            { 1 << 5, 0xffffffff, 0, 0 },                           /* relaxed timing, please */
            { 64, 64, 0, 0 },                                       /* CPUs at the most */
        };
        const uint32_t *r = say[index - 0x40000000];

        *eax = r[0];
        *ebx = r[1];
        *ecx = r[2];
        *edx = r[3];
        return;
    } else if (index >= 0x40000000) {
        limit = 0x40000001;
""")])

# ---- 3. the log
s = open(ROOT + "target/i386/tcg/system/excp_helper.c").read()
for old, new in (('#include "stands.c.inc"\n', '#include "stands.c.inc"\n#include "windows.c.inc"\n'),
                 ("            cpu_stand_look();\n", "            cpu_stand_look();\n            if (x86_for_windows()) {\n                cpu_windows_look();\n            }\n")):
    if s.count(old) != 1:
        sys.exit("windows.py: excp_helper.c: %s" % old)
    s = s.replace(old, new)
i = s.index("static void *cpu_times_thread(void *opaque)")
s = s[:i] + "static void cpu_windows_look(void);\n\n" + s[i:]
if '#include "hw/i386/apic.h"\n' not in s:
    s = s.replace('#include "tcg/helper-tcg.h"\n', '#include "tcg/helper-tcg.h"\n#include "hw/i386/apic.h"\n', 1)
open(ROOT + "target/i386/tcg/system/excp_helper.c", "w").write(s)
open(ROOT + "target/i386/tcg/system/windows.c.inc", "w").write(open(os.path.join(HERE, "windows.c.inc")).read())
print("windows: excp_helper.c OK")
