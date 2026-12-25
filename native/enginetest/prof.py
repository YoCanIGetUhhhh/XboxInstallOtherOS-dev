#!/usr/bin/env python3
"""prof.py <qemu-src> (after native/tcg/apply.py): only for tests, a profile of the virtual CPUs with UWP_PROF=<file>.  See prof.c.inc."""
import os, shutil, sys

ROOT = sys.argv[1].rstrip("/\\") + "/"
HERE = os.path.dirname(os.path.abspath(__file__)) + "/"


def sub(path, pairs):
    s = open(ROOT + path, encoding="utf-8").read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("prof.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w", encoding="utf-8", newline="\n").write(s)
    print("prof: %s OK" % path)


shutil.copy(HERE + "prof.c.inc", ROOT + "target/i386/tcg/system/prof.c.inc")
sub("include/hw/core/cpu.h", [("""    uint32_t time_blocks;
""", """    uint32_t time_blocks;
    uint32_t prof_blocks;
    uint8_t prof_from;
""")])
sub("include/exec/translation-block.h", [("""    uint32_t jmp_dest[2];
};""", """    uint32_t jmp_dest[2];
    uint32_t prof_key;
};""")])
sub("accel/tcg/cpu-exec.c", [("""                cpu->time_blocks++;
""", """                cpu->time_blocks++;
                if (unlikely(uwp_prof_block)) {
                    uwp_prof_block(cpu, tb, cpu->prof_from);
                }
"""), ("""static int __attribute__((noinline))
cpu_exec_loop(CPUState *cpu, SyncClocks *sc)
{
""", """void (*uwp_prof_block)(CPUState *cs, TranslationBlock *tb, int from);
void (*uwp_prof_gone)(TranslationBlock *tb, int why);
void (*uwp_prof_write)(CPUState *cs, uint64_t phys, uintptr_t ra, int gone, bool empty);

static int __attribute__((noinline))
cpu_exec_loop(CPUState *cpu, SyncClocks *sc)
{
""")])
sub("accel/tcg/translate-all.c", [("""    tb_store_start(cpu);
    if (tcg_store_enabled""", """    cpu->prof_from = 0;
    tb_store_start(cpu);
    if (tcg_store_enabled"""), ("""        tb = tb_from_store(cpu, pc, cs_base, flags, cflags, phys_pc, host_pc);
        if (tb) {
""", """        tb = tb_from_store(cpu, pc, cs_base, flags, cflags, phys_pc, host_pc);
        if (tb) {
            cpu->prof_from = 1;
""")])
sub("accel/tcg/tb-maint.c", [("""static void tb_evict_region(int r)
{
""", """extern void (*uwp_prof_gone)(TranslationBlock *tb, int why);
extern void (*uwp_prof_write)(CPUState *cs, uint64_t phys, uintptr_t ra, int gone, bool empty);

static void tb_evict_region(int r)
{
"""), ("""static void tb_phys_invalidate__locked(TranslationBlock *tb)
{
""", """static void tb_phys_invalidate__locked(TranslationBlock *tb)
{
    if (unlikely(uwp_prof_gone)) {
        uwp_prof_gone(tb, 2);
    }
"""), ("""void tb_phys_invalidate(TranslationBlock *tb, tb_page_addr_t page_addr)
{
    if (page_addr == -1""", """void tb_phys_invalidate(TranslationBlock *tb, tb_page_addr_t page_addr)
{
    if (unlikely(uwp_prof_gone)) {
        uwp_prof_gone(tb, 4);
    }
    if (page_addr == -1"""), ("""    TranslationBlock *tb;
    PageForEachNext n;
#ifdef TARGET_HAS_PRECISE_SMC
    bool current_tb_modified = false;
    TranslationBlock *current_tb = retaddr ? tcg_tb_lookup(retaddr) : NULL;
""", """    TranslationBlock *tb;
    PageForEachNext n;
    int prof_gone = 0;
#ifdef TARGET_HAS_PRECISE_SMC
    bool current_tb_modified = false;
    TranslationBlock *current_tb = retaddr ? tcg_tb_lookup(retaddr) : NULL;
"""), ("""                cpu_restore_state_from_tb(current_cpu, current_tb, retaddr);
            }
#endif /* TARGET_HAS_PRECISE_SMC */
            tb_phys_invalidate__locked(tb);
""", """                cpu_restore_state_from_tb(current_cpu, current_tb, retaddr);
            }
#endif /* TARGET_HAS_PRECISE_SMC */
            tb_phys_invalidate__locked(tb);
            prof_gone++;
"""), ("""    /* if no code remaining, no need to continue to use slow writes */
    if (!p->first_tb) {
        tlb_unprotect_code(start);
    }
""", """    if (unlikely(uwp_prof_write)) {
        uwp_prof_write(current_cpu, start, retaddr, prof_gone, !p->first_tb);
    }
    /* if no code remaining, no need to continue to use slow writes */
    if (!p->first_tb) {
        tlb_unprotect_code(start);
    }
""")])
s = open(ROOT + "accel/tcg/tb-maint.c", encoding="utf-8").read()
for name in ("static void tb_evict_region(int r)", "static void tb_sweep_region(int r)"):
    i = s.index(name + "\n{")
    k = s.index("        qemu_spin_lock(&tb->jmp_lock);\n", i)
    s = s[:k] + """        if (unlikely(uwp_prof_gone)) {
            uwp_prof_gone(tb, 3);
        }
""" + s[k:]
open(ROOT + "accel/tcg/tb-maint.c", "w", encoding="utf-8", newline="\n").write(s)
sub("target/i386/tcg/system/excp_helper.c", [("""#include "names.c.inc"
""", """#include "names.c.inc"
#include "prof.c.inc"
"""), ("""    if (!started && !(e && *e == '0')) {
        started = true;
""", """    if (!started && !(e && *e == '0')) {
        started = true;
        prof_start();
"""), ("""        qatomic_set(&cpu_times_quit, true);
        qemu_thread_join(&cpu_times);
""", """        qatomic_set(&cpu_times_quit, true);
        prof_stop();
        qemu_thread_join(&cpu_times);
"""), ("""#include "cpu.h"
#include "exec/cpu_ldst.h"
""", """#include "cpu.h"
#include "exec/exec-all.h"
#include "exec/translation-block.h"
#include "tcg/tcg.h"
#include "exec/cpu_ldst.h"
""")])
