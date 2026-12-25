#!/usr/bin/env python3
"""trace.py <qemu-src> (after prof.py): only for tests, each block counts how often it runs; UWP_TRACE=<file>.  See trace.c.inc."""
import os, shutil, sys

ROOT = sys.argv[1].rstrip("/\\") + "/"
HERE = os.path.dirname(os.path.abspath(__file__)) + "/"


def sub(path, pairs):
    s = open(ROOT + path, encoding="utf-8").read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("trace.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w", encoding="utf-8", newline="\n").write(s)
    print("trace: %s OK" % path)


shutil.copy(HERE + "trace.c.inc", ROOT + "target/i386/tcg/system/trace.c.inc")
sub("include/exec/translation-block.h", [("""    uint32_t jmp_dest[2];
""", """    uint32_t jmp_dest[2];
    uint32_t exec_cnt;
""")])
sub("tcg/i386/tcg-target.c.inc", [("""static void tcg_out_tb_start(TCGContext *s)
{
""", """static void tcg_out_exec_cnt(TCGContext *s)
{
    TranslationBlock *tb = s->gen_tb;

    tb->exec_cnt = 0;
    tcg_out8(s, 0x9c);
    tcg_out8(s, 0xff);
    tcg_out8(s, 0x05);
    tcg_out32(s, (char *)&tb->exec_cnt - ((char *)s->code_ptr + 4));
    tcg_out8(s, 0x9d);
}

static void tcg_out_tb_start(TCGContext *s)
{
    tcg_out_exec_cnt(s);
""")])
sub("tcg/direct.c.inc", [("""    s->bail_slot = d->no_group ? -1 : d->slot;
    s->bail_cc = tcg_guest_cc_dynamic;

    if (before) {""", """    s->bail_slot = d->no_group ? -1 : d->slot;
    s->bail_cc = tcg_guest_cc_dynamic;
    tcg_out_exec_cnt(s);

    if (before) {""")])
sub("accel/tcg/cpu-exec.c", [("""                cpu->time_blocks++;
""", """                cpu->time_blocks++;
                if (unlikely(uwp_trace_block)) {
                    uwp_trace_block(cpu, tb);
                }
"""), ("""static int __attribute__((noinline))
cpu_exec_loop(CPUState *cpu, SyncClocks *sc)
{
""", """void (*uwp_trace_block)(CPUState *cs, TranslationBlock *tb);

static int __attribute__((noinline))
cpu_exec_loop(CPUState *cpu, SyncClocks *sc)
{
""")])
sub("target/i386/tcg/system/excp_helper.c", [("""#include "prof.c.inc"
""", """#include "prof.c.inc"
#include "trace.c.inc"
"""), ("""        prof_start();
""", """        prof_start();
        trace_start();
"""), ("""        prof_stop();
""", """        prof_stop();
        trace_stop();
""")])
