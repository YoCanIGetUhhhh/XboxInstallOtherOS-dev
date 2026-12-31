#!/usr/bin/env python3
"""inherit.py <qemu-src> (after owners.py): a program that is not known gets the addresses of the kernel from the one before.

A virtual CPU remembers the addresses of 16 programs.  If another one comes, it takes the place of the one that was not in use for
the longest time.  Everything was forgotten then, and the table became a small one with 512 places, because most programs are small.
But the table for the kernel of Windows needs 16000 places, and most of its addresses are the same for all programs: the CPU of a
real PC keeps them, too (global pages).  With 80 new ones per second Windows looked up 160000 addresses per second only for this.

Now the table for the kernel stays, and only the addresses that belong to the program before are forgotten.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("inherit.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("inherit: %s OK" % path)


sub("accel/tcg/cputlb.c", [("""/* True: it was not known (any more) */
static bool tlb_switch_to(""", """/* Only entries that are the same for all address spaces stay in this table. */
static void tlb_drop_local_locked(CPUState *cpu, int m)
{
    CPUTLBDesc *desc = cpu->neg.tlb.d[m];
    CPUTLBDescFast *fast = &cpu->neg.tlb.f[TLB_F(m)];

    for (int i = 0; i < CPU_VTLB_SIZE; i++) {
        flat_drop_both_locked(desc, &desc->vtable[i]);
    }
    memset(desc->vtable, -1, sizeof(desc->vtable));
    desc->vindex = 0;
    for (int i = 0; i < ARRAY_SIZE(desc->local); i++) {
        for (uint64_t left = desc->local[i]; left; left &= left - 1) {
            unsigned b = ctz64(left);
            CPUTLBGroup *g = &desc->group[i * 64 + b];

            for (uint64_t u = g->used & ~g->global; u; u &= u - 1) {
                size_t n = ((size_t)(i * 64 + b) << TLB_GROUP_BITS) + ctz64(u);

                flat_drop_both_locked(desc, &fast->table[n]);
                memset(&fast->table[n], -1, sizeof(CPUTLBEntry));
                desc->check[n].page = 0;
            }
            g->used &= g->global;
            if (!g->used) {
                desc->used[i] &= ~(1ull << b);
            }
        }
        desc->local[i] = 0;
    }
}

/* True: it was not known (any more) */
static bool tlb_switch_to("""), ("""    unsigned gone = 0;
    uint16_t work;

    assert_cpu_is_self(cpu);
    tcg_debug_assert(!cs->idxmap || cs->idxmap == idxmap);
""", """    unsigned gone = 0;
    uint16_t work, stay = 0;    /* @stay: tables that keep what is the same for all address spaces */

    assert_cpu_is_self(cpu);
    tcg_debug_assert(!cs->idxmap || cs->idxmap == idxmap);
"""), ("""        empty |= next->stale;
        if (next->jc_stale && !empty) {
""", """        if (fresh && !next->stale && tlb_keep_on(cpu)) {
            stay = idxmap & cs->high & c->dirty;
        }
        empty |= next->stale;
        if (next->jc_stale && !empty) {
"""), ("""    if (gone && !empty && !all) {
        tlb_forget_gone(cpu, gone);
    }

    work = (empty ? idxmap : 0) | cs->nonglobal;
""", """    if (gone && !empty && !all) {
        tlb_forget_gone(cpu, gone);
    }

    work = (empty ? idxmap & ~stay : 0) | cs->nonglobal;
"""), ("""    if (empty) {
        if (fresh) {
            /* Another program: its table of addresses may be a small one. */
            for (work = idxmap; work != 0; work &= work - 1) {
""", """    if (stay) {
        qemu_spin_lock(&c->lock);
        tlb_forget_stack(cpu);
        for (work = stay; work != 0; work &= work - 1) {
            tlb_drop_local_locked(cpu, ctz32(work));
        }
        if (all) {
            tlb_recheck_locked(cpu, stay, true);
        }
        qemu_spin_unlock(&c->lock);
        if (missed) {
            tlb_pages_own(cpu);
        }
        if (gone && !all) {
            tlb_forget_gone(cpu, gone);
        }
    }
    if (empty) {
        if (fresh) {
            /* Another program: its table of addresses may be a small one. */
            for (work = idxmap & ~stay; work != 0; work &= work - 1) {
""")])
