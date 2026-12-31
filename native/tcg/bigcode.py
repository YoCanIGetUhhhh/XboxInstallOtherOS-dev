#!/usr/bin/env python3
"""bigcode.py <qemu-src> (after keep.py): code in a large page of the guest's memory.

INVLPG with any address in a large page (2 MB) says that all of it can be somewhere else now.  The table that finds the next block
of code forgot only the 4 KB around the address (as QEMU itself does), so the old code could still run at the other places of the
page.  Now each address space knows in which large pages it has run code; if one of them changes, its table is emptied.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("bigcode.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("bigcode: %s OK" % path)


sub("accel/tcg/cputlb.c", [("""    CPUTLBCheck *check;         /* 0: the jump caches have nothing from there any more */
} CPUTLBCode;
""", """    CPUTLBCheck *check;         /* 0: the jump caches have nothing from there any more */
    unsigned nbig;              /* large pages with code, in pieces of 2 MB; more than there is place for: all of them */
    vaddr big[32];
} CPUTLBCode;

static inline bool tlb_code_is_big(const CPUTLBCode *k, vaddr page)
{
    for (int i = MIN(k->nbig, ARRAY_SIZE(k->big)); i > 0; i--) {
        if (k->big[i - 1] == page >> 21) {
            return true;
        }
    }
    return k->nbig > ARRAY_SIZE(k->big);
}
"""), ("""    tlb_walk_flush(cpu, false);
    tb_ras_clear_page(cpu, page);
    for (int slot = 0; slot < TB_JC_SLOTS; slot++) {
""", """    tlb_walk_flush(cpu, false);
    for (int private = 0; private < 2; private++) {
        if (unlikely(tlb_code_is_big(private ? &cs->cur->code : &cs->kernel_code, page))) {
            tlb_clear_jmp_cache(cpu, private);
        }
    }
    tb_ras_clear_page(cpu, page);
    for (int slot = 0; slot < TB_JC_SLOTS; slot++) {
"""), ("""        if (ctx->used && ctx != cs->cur && !ctx->stale && !ctx->jc_stale) {
            for (uint32_t m = tb_jc_private_slots; m; m &= m - 1) {
""", """        if (ctx->used && ctx != cs->cur && !ctx->stale && !ctx->jc_stale) {
            if (unlikely(tlb_code_is_big(&ctx->code, page))) {
                ctx->jc_stale = true;
                continue;
            }
            for (uint32_t m = tb_jc_private_slots; m; m &= m - 1) {
"""), ("""static void tlb_flush_page_jmp_cache(CPUState *cpu, vaddr page, bool all)
{
""", """static void tlb_clear_jmp_cache(CPUState *cpu, bool private);

static void tlb_flush_page_jmp_cache(CPUState *cpu, vaddr page, bool all)
{
"""), ("""    k->more = false;
    k->last = -1;
}

/* The place of @page""", """    k->more = false;
    k->last = -1;
    k->nbig = 0;
}

/* Code from @page goes into a jump cache: is it a part of a large page? */
static void tlb_code_big(CPUState *cpu, CPUTLBCode *k, vaddr page)
{
    int mmu_idx = cpu_mmu_index(cpu, true), bits = TARGET_LONG_BITS;

    if ((tlb_untag(tlb_entry(cpu, mmu_idx, page)->addr_code) & (TARGET_PAGE_MASK | TLB_INVALID_MASK)) == page) {
        bits = cpu->neg.tlb.d[mmu_idx]->fulltlb[tlb_index(cpu, mmu_idx, page)].lg_page_size;
        if (likely(bits <= TARGET_PAGE_BITS)) {
            return;
        }
    }
    if (bits > 22 && bits < TARGET_LONG_BITS) {
        k->nbig = ARRAY_SIZE(k->big) + 1;
    } else if (!tlb_code_is_big(k, page)) {
        if (k->nbig < ARRAY_SIZE(k->big)) {
            k->big[k->nbig] = page >> 21;
        }
        k->nbig++;
    }
}

/* The place of @page"""), ("""    if (page == k->last && k->n) {
        return;
    }
    h = k->size ? tlb_code_hash(k, page) : 0;
""", """    if (page == k->last && k->n) {
        return;
    }
    tlb_code_big(cpu, k, page);
    h = k->size ? tlb_code_hash(k, page) : 0;
""")])
