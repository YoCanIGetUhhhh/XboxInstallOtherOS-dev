#!/usr/bin/env python3
"""shadow.py <qemu-src> (after forget.py): STI.

Interrupts come only after the instruction that follows STI.  QEMU ends its block after STI and once more after the next instruction, and
goes through its main loop both times (180 ns).  loop.py avoided that if a NOP follows, as in Linux's kernel.  In Windows other
instructions follow: each call of its kernel begins with STI and a MOV.

Now STI is an instruction like any other.  Only if an interrupt is waiting already, the CPU goes to the main loop, with the mark that
the next instruction comes first.  An interrupt that comes later stops the CPU as always.
"""
import re
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("shadow.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("shadow: %s OK" % path)


sub("target/i386/tcg/emit.c.inc", [("""    if (!(s->flags & (HF_TF_MASK | HF_RF_MASK | HF_INHIBIT_IRQ_MASK)) &&
        s->jmp_opt && nop_at(s, s->pc)) {
        /* Take interrupts after the next instruction, which does nothing. */
        s->sti_nop = 1;
        return;
    }
    s->base.is_jmp = DISAS_EOB_INHIBIT_IRQ;
""", """    if (!(s->flags & (HF_TF_MASK | HF_RF_MASK | HF_INHIBIT_IRQ_MASK)) && s->jmp_opt) {
        gen_sti_waiting(s);
        return;
    }
    s->base.is_jmp = DISAS_EOB_INHIBIT_IRQ;
"""), ("""static void gen_STI(DisasContext *s, X86DecodedInsn *decode)
{
""", """/*
 * An interrupt that is waiting already has to come after the next instruction: then the main loop goes on, with the mark for that.
 * If there is none, nothing is special from here on.
 */
static void gen_sti_waiting(DisasContext *s)
{
#ifndef CONFIG_USER_ONLY
    TCGLabel *l = gen_new_label();
    TCGv_i32 t = tcg_temp_new_i32();
    target_ulong pc_save = s->pc_save;
    bool page_only = s->eip_page_only;
    uint32_t flags = s->flags;

    gen_update_cc_op(s);
    /* After the store of IF: other CPUs first set this, and then stop the block. */
    tcg_gen_ld_i32(t, tcg_env,
                   (intptr_t)offsetof(X86CPU, parent_obj.interrupt_request) -
                   (intptr_t)offsetof(X86CPU, env));
    tcg_gen_brcondi_i32(TCG_COND_EQ, t, 0, l);
    gen_set_hflag(s, HF_INHIBIT_IRQ_MASK);
    gen_update_eip_next(s);
    tcg_gen_exit_tb(NULL, 0);
    gen_set_label(l);
    s->flags = flags;
    s->pc_save = pc_save;
    s->eip_page_only = page_only;
#endif
}

static void gen_STI(DisasContext *s, X86DecodedInsn *decode)
{
""")])

path = "target/i386/tcg/translate.c"
s = open(ROOT + path).read()
for old in ("""    uint8_t sti_nop;       /* 1: after STI, 2: after the NOP behind it */
""", """            if (dc->sti_nop && dc->sti_nop++ == 2) {
                dc->sti_nop = 0;
                gen_check_interrupt(dc);
            }
""", """    dc->sti_nop = 0;
""", """    if (dc->sti_nop && dc->base.is_jmp == DISAS_TOO_MANY) {
        /* The NOP does not fit into the block. */
        dc->base.is_jmp = DISAS_EOB_NEXT;
    }
"""):
    if s.count(old) != 1:
        sys.exit("shadow.py: %s: found %d matches for:\n%s" % (path, s.count(old), old))
    s = s.replace(old, "")
s, n = re.subn(r"/\* In the middle of a block: leave it if there is an interrupt\. \*/\nstatic void gen_check_interrupt\(DisasContext \*s\)\n\{\n.*?\n\}\n\n", "", s, flags=re.S)
if n != 1 or "sti_nop" in s or "gen_check_interrupt" in s:
    sys.exit("shadow.py: gen_check_interrupt")
open(ROOT + path, "w").write(s)
path = "target/i386/tcg/flags-ahead.c.inc"
s = open(ROOT + path).read()
s, n = re.subn(r"/\* Is there a complete NOP at this address, in the same page\? \*/\nstatic bool nop_at\(DisasContext \*s, target_ulong pc\)\n\{\n.*?\n\}\n", "", s, flags=re.S)
if n != 1:
    sys.exit("shadow.py: nop_at")
open(ROOT + path, "w").write(s)
print("shadow: translate.c, flags-ahead.c.inc OK")
