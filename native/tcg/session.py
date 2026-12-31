#!/usr/bin/env python3
"""session.py <qemu-src> (after bigcode.py): code of the kernel that is not the same for all programs.

All code of Linux's kernel is at the same place for every program, and marked as such ("global").  Windows has a part of its
kernel, the one for windows and pictures, in an area for each session, and that is not global.  The table that finds the next block
of kernel code was emptied at each switch to another program once such code had run - unless Windows had made the CPU forget all
addresses in between: then the mark was gone, but the addresses of this code were still known, and the code of one program could
run for another one that has something else there.

Now the pages with such code have a list of their own.  At a switch they are compared with the page tables of the next program, and
only those that are different are taken out: nothing at all if both programs belong to the same session.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("session.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("session: %s OK" % path)


sub("accel/tcg/cputlb.c", [("""    CPUTLBCode kernel_code;     /* for the jump caches that are not private */
""", """    CPUTLBCode kernel_code;     /* for the jump caches that are not private */
    CPUTLBCode session_code;    /* the same, pages that are not global */
"""), ("""    for (int private = 0; private < 2; private++) {
        if (unlikely(tlb_code_is_big(private ? &cs->cur->code : &cs->kernel_code, page))) {
""", """    for (int private = 0; private < 2; private++) {
        if (unlikely(tlb_code_is_big(private ? &cs->cur->code : &cs->kernel_code, page) ||
                     (!private && tlb_code_is_big(&cs->session_code, page)))) {
"""), ("""    tlb_code_reset(private ? &cpu->neg.tlb.c.ctxs->cur->code : &cpu->neg.tlb.c.ctxs->kernel_code);
    tb_ras_clear(cpu);
""", """    tlb_code_reset(private ? &cpu->neg.tlb.c.ctxs->cur->code : &cpu->neg.tlb.c.ctxs->kernel_code);
    if (!private) {
        tlb_code_reset(&cpu->neg.tlb.c.ctxs->session_code);
    }
    tb_ras_clear(cpu);
"""), ("""/* The place of @page in the hash table, or the one where it would be */
""", """/* Is this page with code of the kernel the same for all programs?  The entry of the TLB says so; it has just been used. */
static bool tlb_code_global(CPUState *cpu, vaddr page)
{
    int mmu_idx = cpu_mmu_index(cpu, true);

    return (tlb_untag(tlb_entry(cpu, mmu_idx, page)->addr_code) & (TARGET_PAGE_MASK | TLB_INVALID_MASK)) == page &&
           cpu->neg.tlb.d[mmu_idx]->fulltlb[tlb_index(cpu, mmu_idx, page)].scope != TLB_SCOPE_CONTEXT;
}

/* The place of @page in the hash table, or the one where it would be */
"""), ("""    CPUTLBCode *k = (tb_jc_private_slots >> slot) & 1 ? &cs->cur->code : &cs->kernel_code;
    unsigned h, i;

    page &= TARGET_PAGE_MASK;
""", """    CPUTLBCode *k;
    unsigned h, i;

    page &= TARGET_PAGE_MASK;
    k = (tb_jc_private_slots >> slot) & 1 ? &cs->cur->code : tlb_code_global(cpu, page) ? &cs->kernel_code : &cs->session_code;
"""), ("""static void tlb_recheck_code(CPUState *cpu, bool private)
{
    CPUTLBContexts *cs = cpu->neg.tlb.c.ctxs;
    CPUTLBCode *k = private ? &cs->cur->code : &cs->kernel_code;
    unsigned changed = 0;
""", """static void tlb_recheck_list(CPUState *cpu, CPUTLBCode *k, bool private, unsigned most)
{
    unsigned changed = 0;
"""), ("""            if (++changed > 64) {
""", """            if (++changed > most) {
"""), ("""void tlb_switch_context(CPUState *cpu, uint32_t tag, bool keep, uint64_t from,
""", """static void tlb_recheck_code(CPUState *cpu, bool private)
{
    CPUTLBContexts *cs = cpu->neg.tlb.c.ctxs;

    tlb_recheck_list(cpu, private ? &cs->cur->code : &cs->kernel_code, private, 64);
    if (!private && cs->session_code.n) {
        tlb_recheck_list(cpu, &cs->session_code, false, 512);
    }
}

void tlb_switch_context(CPUState *cpu, uint32_t tag, bool keep, uint64_t from,
"""), ("""    if (unlikely(cs->nonglobal_code)) {
        tlb_clear_jmp_cache(cpu, false);
    }
}
""", """    if (cs->session_code.n || cs->session_code.more) {
        tlb_recheck_list(cpu, &cs->session_code, false, 512);
    }
}
""")])
