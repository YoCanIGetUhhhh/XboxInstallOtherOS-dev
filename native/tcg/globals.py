#!/usr/bin/env python3
"""globals.py <qemu-src> (after session.py): what is global stays known at a switch to another program, without a look at it.

At a switch between programs the engine compares every address it knows with the page tables of the next one (keep.py), instead of
looking all of them up again.  For Linux's kernel that is not needed: its addresses are in tables of their own (SMAP).  Windows works
without SMAP, so the addresses of its kernel are in the same tables as those of the program that the kernel works for - and all of
them were compared at each switch: 1000 to 4000 addresses, 2000 to 6500 times per second, and the kernel of Windows switches even
more often than it goes on with another program (KiAttachProcess).  While Windows set up its devices, a third of its whole time
went into this.

Pages that are marked as global are the same for all programs: that is what the mark says, and a CPU keeps them at a switch, too.
If one of them changes, the system says so (INVLPG, which is done for the tables of all programs, or CR4.PGE off and on, after which
everything is compared).  So a switch only looks at the others now: each group of 64 entries knows which of its entries are global,
and there is a list of the groups with any others.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new, *want in pairs:
        n = s.count(old)
        if n != (want[0] if want else 1):
            sys.exit("globals.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("globals: %s OK" % path)


sub("include/hw/core/cpu.h", [("""    uint64_t used;              /* one bit for each entry */
    uint64_t region;            /* the 256 KB they are for; -1: not all for the same, or not plain */
""", """    uint64_t used;              /* one bit for each entry */
    uint64_t global;            /* those of them that are the same for all programs */
    uint64_t region;            /* the 256 KB the others are for; -1: not all for the same, or not plain */
"""), ("""    uint64_t used[TLB_MAX_GROUPS / 64];
""", """    uint64_t used[TLB_MAX_GROUPS / 64];
    /* Those of them with entries that are not global: see tlb_recheck_locked() */
    uint64_t local[TLB_MAX_GROUPS / 64];
""")])

sub("include/exec/cputlb.h", [("""uint64_t x86_recheck_64(CPUState *cs, const CPUTLBCheck *k, uint64_t *used);
""", """uint64_t x86_recheck_64(CPUState *cs, const CPUTLBCheck *k, uint64_t which, uint64_t *used);
""")])

sub("target/i386/tcg/system/excp_helper.c", [("""/*
 * Which of these 64 entries differ from the page tables?  @used: those that
 * are in use.
 */
uint64_t x86_recheck_64(CPUState *cs, const CPUTLBCheck *k, uint64_t *used)
{
""", """/*
 * Which of the entries @which of these 64 differ from the page tables?  @used: those that
 * are in use.
 */
uint64_t x86_recheck_64(CPUState *cs, const CPUTLBCheck *k, uint64_t which, uint64_t *used)
{
"""), ("""    for (int j = 0; j < 64; j++) {
        uint64_t page = k[j].page, now;

        if (!page) {
""", """    for (; which; which &= which - 1) {
        int j = ctz64(which);
        uint64_t page = k[j].page, now;

        if (!page) {
"""), (""" * The usual case of x86_recheck_64(): all entries are for the same 256 KB, so their entries in the page tables are neighbours,
 * too.  False: it has to be done one by one.
 */
""", """ * The usual case of x86_recheck_64(): all entries (without the global ones) are for the same 256 KB, so their entries in the page
 * tables are neighbours, too.  False: it has to be done one by one.
 */
"""), ("""    *differ = g->used & ~d;
#else
    for (uint64_t u = g->used; u; u &= u - 1) {
""", """    *differ = g->used & ~g->global & ~d;
#else
    for (uint64_t u = g->used & ~g->global; u; u &= u - 1) {
""")])

sub("accel/tcg/cputlb.c", [("""        memset(&desc->check[group << TLB_GROUP_BITS], 0, sizeof(CPUTLBCheck) << TLB_GROUP_BITS);
        desc->group[group].used = 0;
""", """        memset(&desc->check[group << TLB_GROUP_BITS], 0, sizeof(CPUTLBCheck) << TLB_GROUP_BITS);
        desc->group[group].used = 0;
        desc->group[group].global = 0;
"""), ("""static inline void tlb_set_group(CPUTLBDesc *desc, size_t index, uint64_t page, uint64_t pte, bool plain)
{
    CPUTLBGroup *g = &desc->group[index >> TLB_GROUP_BITS];
    uint64_t region = plain ? page >> (TARGET_PAGE_BITS + TLB_GROUP_BITS) : -1;

    QEMU_BUILD_BUG_ON(TLB_GROUP_BITS != 6);
    if (!g->used) {
        g->region = region;
    } else if (g->region != region) {
        g->region = -1;
    }
    g->pte[index % 64] = pte;
    g->used |= 1ull << (index % 64);
}
""", """static inline void tlb_set_group(CPUTLBDesc *desc, size_t index, uint64_t page, uint64_t pte, bool plain, bool global)
{
    size_t n = index >> TLB_GROUP_BITS;
    CPUTLBGroup *g = &desc->group[n];
    uint64_t region = plain ? page >> (TARGET_PAGE_BITS + TLB_GROUP_BITS) : -1, bit = 1ull << (index % 64);

    QEMU_BUILD_BUG_ON(TLB_GROUP_BITS != 6);
    g->pte[index % 64] = pte;
    g->used |= bit;
    if (global) {
        g->global |= bit;
        return;
    }
    g->global &= ~bit;
    if (!(g->used & ~g->global & ~bit)) {
        g->region = region;
    } else if (g->region != region) {
        g->region = -1;
    }
    desc->local[n / 64] |= 1ull << (n % 64);
}
"""), ("""    tlb_set_group(desc, index, page, full->extra.x86.pte, full->extra.x86.plain);
}
""", """    tlb_set_group(desc, index, page, full->extra.x86.pte, full->extra.x86.plain, full->scope == TLB_SCOPE_GLOBAL);
}
"""), ("""    memset(desc->used, 0, sizeof(desc->used));
    UWP_MEM_ADD(TLB, n *""", """    memset(desc->used, 0, sizeof(desc->used));
    memset(desc->local, 0, sizeof(desc->local));
    UWP_MEM_ADD(TLB, n *"""), ("""            tlb_set_group(&tmp, index, old_check[i].page, old_check[i].pte,
                          x86_check_is_plain(old_check[i].page, old_check[i].pte));
""", """            tlb_set_group(&tmp, index, old_check[i].page, old_check[i].pte,
                          x86_check_is_plain(old_check[i].page, old_check[i].pte),
                          desc->group[i >> TLB_GROUP_BITS].global >> (i % 64) & 1);
"""), ("""    memcpy(desc->used, tmp.used, sizeof(desc->used));
    desc->n_evicted = 0;
""", """    memcpy(desc->used, tmp.used, sizeof(desc->used));
    memcpy(desc->local, tmp.local, sizeof(desc->local));
    desc->n_evicted = 0;
"""), ("""        desc->used[i] = 0;
    }
""", """        desc->used[i] = 0;
        desc->local[i] = 0;
    }
"""), ("""/* Compare all entries of the current address space with the page tables. */
static void tlb_recheck_locked(CPUState *cpu, uint16_t idxmap)
{
""", """/*
 * Compare all entries of the current address space with the page tables.  @all: also those that are the same for all programs.
 * They only change when the system says so.
 */
static void tlb_recheck_locked(CPUState *cpu, uint16_t idxmap, bool all)
{
"""), ("""        for (int i = 0; i < ARRAY_SIZE(desc->used); i++) {
            for (uint64_t used = desc->used[i]; used; used &= used - 1) {
                unsigned b = ctz64(used);
                size_t first = (size_t)(i * 64 + b) << TLB_GROUP_BITS;
                CPUTLBGroup *g = &desc->group[i * 64 + b];
                uint64_t any = g->used, differ;
                bool again = false;

                if (unlikely(!x86_recheck_group(cpu, g, &differ))) {
                    differ = x86_recheck_64(cpu, &desc->check[first], &any);
                    again = !(round % 8);
                }
                cpu->neg.tlb.c.compared += ctpop64(any);
                differ |= any & turn;
                g->used = any & ~differ;
                if (differ == any) {
                    desc->used[i] &= ~(1ull << b);
                }
""", """        for (int i = 0; i < ARRAY_SIZE(desc->used); i++) {
            for (uint64_t used = all ? desc->used[i] : desc->local[i]; used; used &= used - 1) {
                unsigned b = ctz64(used);
                size_t first = (size_t)(i * 64 + b) << TLB_GROUP_BITS;
                CPUTLBGroup *g = &desc->group[i * 64 + b];
                uint64_t any = g->used & ~g->global, differ = 0, more, gone;
                bool again = false;

                if (any && unlikely(!x86_recheck_group(cpu, g, &differ))) {
                    differ = x86_recheck_64(cpu, &desc->check[first], any, &more);
                    differ |= any & ~more;
                    any = more;
                    again = !(round % 8);
                }
                differ |= any & turn;
                if (unlikely(all && (g->used & g->global))) {
                    gone = x86_recheck_64(cpu, &desc->check[first], g->used & g->global, &more);
                    differ |= gone | (g->used & g->global & ~more);
                    any |= more;
                }
                cpu->neg.tlb.c.compared += ctpop64(any);
                g->used &= ~differ;
                g->global &= g->used;
                if (!(g->used & ~g->global)) {
                    desc->local[i] &= ~(1ull << b);
                }
                if (!g->used) {
                    desc->used[i] &= ~(1ull << b);
                }
"""), ("""                    uint64_t left = g->used;

                    for (g->used = 0; left; left &= left - 1) {
                        const CPUTLBCheck *k = &desc->check[first + ctz64(left)];

                        tlb_set_group(desc, first + ctz64(left), k->page, k->pte, x86_check_is_plain(k->page, k->pte));
                    }
""", """                    uint64_t left = g->used & ~g->global;

                    for (g->used = g->global; left; left &= left - 1) {
                        const CPUTLBCheck *k = &desc->check[first + ctz64(left)];

                        tlb_set_group(desc, first + ctz64(left), k->page, k->pte, x86_check_is_plain(k->page, k->pte), false);
                    }
"""), ("""        uint64_t any, differ = x86_recheck_64(cpu, &k->check[first], &any);
""", """        uint64_t any, differ = x86_recheck_64(cpu, &k->check[first], -1, &any);
"""), ("""    bool empty = false, fresh;
    uint16_t work;
""", """    bool empty = false, fresh, all = false;
    uint16_t work;
"""), ("""        keep &= !next->check;
        next->stale = next->jc_stale = next->check = false;
""", """        keep &= !next->check;
        all = next->check;
        next->stale = next->jc_stale = next->check = false;
"""), ("""        qemu_spin_lock(&c->lock);
        tlb_recheck_locked(cpu, idxmap);
        qemu_spin_unlock(&c->lock);
        tlb_recheck_code(cpu, true);
""", """        qemu_spin_lock(&c->lock);
        tlb_recheck_locked(cpu, idxmap, all);
        qemu_spin_unlock(&c->lock);
        tlb_recheck_code(cpu, true);
"""), ("""    tlb_recheck_locked(cpu, ALL_MMUIDX_BITS);
""", """    tlb_recheck_locked(cpu, ALL_MMUIDX_BITS, true);
""")])
