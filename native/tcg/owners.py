#!/usr/bin/env python3
"""owners.py <qemu-src> (after switches.py): who has to know that a page of the kernel is gone?

Each program has its own table of addresses, also for the addresses that the kernel uses while the program runs.  If the kernel
of Windows forgets a page that is the same for all programs (INVLPG), the 15 other tables have to follow when they are used again.
Windows does that some ten thousand times per second: with each piece of a file, each buffer of a driver.  So a program had missed
more than 128 of them nearly every time it went on, and all its addresses were compared with the page tables: 3900 to 6700 entries,
29000 to 49000 ticks, 5000 to 7000 times per second.  (Measured in a real Windows; the test with a tiny system said 1500 ticks.)

Nearly none of these pages has ever been used by the other programs.  Now a table with 131072 places says for each page (the lowest
17 bits of its number) which address spaces have it, and only those are told.  If a page is gone from a table, its mark goes, too,
unless there is another page with the same lowest bits: in the table both would be at the same place.

Also: entries that nobody uses have to go at some time, so a sixteenth of them was forgotten with each 20th comparison.  Windows
compares 35000 to 70000 times per second (Linux a hundred times less), so all addresses were thrown away 15 times per second and
looked up again.  Now a sixteenth goes at most each 30 ms.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("owners.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("owners: %s OK" % path)


sub("include/hw/core/cpu.h", [("""#define TLB_LARGE_FILTER_BITS 10
""", """#define TLB_LARGE_FILTER_BITS 12
"""), ("""    uint64_t switches;          /* changes of the address space */
""", """    uint64_t gone_one, gone_told, gone_all; /* pages forgotten one by one, how many tables were told, how often all pages */
    uint64_t switches;          /* changes of the address space */
""")])

sub("accel/tcg/cputlb.c", [("""    uint64_t gone_seen;         /* see CPUTLBContexts.gone, unless current */
""", """    /* Pages that were forgotten one by one since this one was in use: see tlb_page_gone().  More: @check */
#define TLB_GONE 128
    unsigned nb_gone;
    bool missed;                /* there were more */
    vaddr gone[TLB_GONE];
"""), ("""    /*
     * Pages that were forgotten one by one, and for which tables: the other address spaces
     * follow when they are used again (tlb_forget_gone).
     */
#define TLB_GONE 128
    uint64_t nb_gone;
    uint64_t gone[TLB_GONE];
    CPUTLBContext ctx[TLB_NB_CTX];
""", """    /*
     * Which address spaces have a page that is the same for all of them?  By the lowest bits of its number, one bit for each of
     * @ctx.  It can say yes too often, never too seldom.  Large pages are in the tables in pieces: @large and @huge.
     */
#define TLB_OWNERS (1 << CPU_TLB_DYN_MAX_BITS)
    uint16_t owner[TLB_OWNERS];
#define TLB_LARGE_ANY_BITS 16
    uint64_t large[1 << (TLB_LARGE_ANY_BITS - 6)];
    unsigned nb_huge;
    vaddr huge[4];
    bool tell_all;              /* a program has code in such a page: it is not only in the tables */
    CPUTLBContext ctx[TLB_NB_CTX];
"""), ("""static void tlb_flush_page_locked(CPUTLBDesc *desc, CPUTLBDescFast *fast, vaddr page);

/* The current address space has not been in use while the last @n pages were forgotten one by one. */
static void tlb_forget_gone(CPUState *cpu, uint64_t n)
{
    CPUTLBCommon *c = &cpu->neg.tlb.c;
    CPUTLBContexts *cs = c->ctxs;

    qemu_spin_lock(&c->lock);
    for (uint64_t k = cs->nb_gone - n; k != cs->nb_gone; k++) {
        vaddr page = cs->gone[k % TLB_GONE] & TARGET_PAGE_MASK;
        uint16_t work = cs->gone[k % TLB_GONE] & ~TARGET_PAGE_MASK;

        for (work &= cs->idxmap & c->dirty & (page >> 63 ? cs->high : -1); work != 0; work &= work - 1) {
            int i = ctz32(work);

            tlb_flush_page_locked(cpu->neg.tlb.d[i], &cpu->neg.tlb.f[TLB_F(i)], page);
        }
    }
    qemu_spin_unlock(&c->lock);
    for (uint64_t k = cs->nb_gone - n; k != cs->nb_gone; k++) {
        vaddr page = cs->gone[k % TLB_GONE] & TARGET_PAGE_MASK;
""", """static void tlb_flush_page_locked(CPUTLBDesc *desc, CPUTLBDescFast *fast, vaddr page);

static inline uint32_t tlb_large_any_hash(vaddr page)
{
    return (uint32_t)(page >> TLB_LARGE_PAGE_BITS) * 0x9E3779B1u >> (32 - TLB_LARGE_ANY_BITS);
}

/* The current address space gets this page, which is the same for all of them (or nobody knows), in a table of its own. */
static inline void tlb_page_own(CPUTLBContexts *cs, vaddr page, const CPUTLBEntryFull *full)
{
    cs->owner[(page >> TARGET_PAGE_BITS) % TLB_OWNERS] |= 1u << (cs->cur - cs->ctx);
    if (unlikely(full->lg_page_size > TARGET_PAGE_BITS)) {
        uint32_t h = tlb_large_any_hash(page);

        cs->large[h / 64] |= 1ull << (h % 64);
        if (full->lg_page_size > TLB_LARGE_PAGE_BITS) {
            for (int i = 0; i < MIN(cs->nb_huge, ARRAY_SIZE(cs->huge)); i++) {
                if (cs->huge[i] == page >> TLB_HUGE_PAGE_BITS) {
                    return;
                }
            }
            if (cs->nb_huge < ARRAY_SIZE(cs->huge)) {
                cs->huge[cs->nb_huge] = page >> TLB_HUGE_PAGE_BITS;
            }
            cs->nb_huge++;
        }
    }
}

/*
 * @page is not in the tables of the current address space any more.  Its mark can go, unless there is another page with the same
 * one: tables have at most as many places as there are marks, so it can only be at the same place, or among the last ones pushed out.
 */
static void tlb_page_disown(CPUState *cpu, vaddr page)
{
    CPUTLBContexts *cs = cpu->neg.tlb.c.ctxs;
    uint16_t bit = 1u << (cs->cur - cs->ctx), *o = &cs->owner[(page >> TARGET_PAGE_BITS) % TLB_OWNERS];
    uint64_t nr = tlb_tag(page);

    if (!(*o & bit)) {
        return;
    }
    for (uint16_t work = cs->idxmap & cpu->neg.tlb.c.dirty; work != 0; work &= work - 1) {
        int i = ctz32(work);
        const CPUTLBDesc *desc = cpu->neg.tlb.d[i];
        const CPUTLBEntry *e = &cpu->neg.tlb.f[TLB_F(i)].table[nr & (tlb_n_entries(&cpu->neg.tlb.f[TLB_F(i)]) - 1)];

        for (int k = -1; k < CPU_VTLB_SIZE; k++, e = &desc->vtable[k]) {
            if (!((e->addr_read ^ nr) % TLB_OWNERS) || !((e->addr_write ^ nr) % TLB_OWNERS) || !((e->addr_code ^ nr) % TLB_OWNERS)) {
                return;
            }
        }
    }
    *o &= ~bit;
}

/* @page is gone: tell the other address spaces. */
static void tlb_page_gone(CPUTLBCommon *c, vaddr page)
{
    CPUTLBContexts *cs = c->ctxs;
    uint32_t h = tlb_large_any_hash(page), who = cs->owner[(page >> TARGET_PAGE_BITS) % TLB_OWNERS];

    QEMU_BUILD_BUG_ON(TLB_NB_CTX > 16);
    c->gone_one++;
    if (unlikely((cs->large[h / 64] >> (h % 64) & 1) || cs->nb_huge > ARRAY_SIZE(cs->huge) || cs->tell_all)) {
        who = -1;
    }
    for (int i = 0; i < MIN(cs->nb_huge, ARRAY_SIZE(cs->huge)); i++) {
        if (unlikely(cs->huge[i] == page >> TLB_HUGE_PAGE_BITS)) {
            who = -1;
        }
    }
    for (who &= MAKE_64BIT_MASK(0, TLB_NB_CTX) & ~(1u << (cs->cur - cs->ctx)); who; who &= who - 1) {
        CPUTLBContext *ctx = &cs->ctx[ctz32(who)];

        if (!ctx->used || ctx->stale || ctx->check) {
            continue;
        }
        c->gone_told++;
        if (ctx->nb_gone < TLB_GONE) {
            ctx->gone[ctx->nb_gone++] = page & TARGET_PAGE_MASK;
        } else {
            ctx->check = ctx->missed = true;
        }
    }
}

/* Everything has been compared: find out again which of these pages the current address space has. */
static void tlb_pages_own(CPUState *cpu)
{
    CPUTLBContexts *cs = cpu->neg.tlb.c.ctxs;
    uint16_t bit = 1u << (cs->cur - cs->ctx);

    for (int i = 0; i < TLB_OWNERS; i++) {
        cs->owner[i] &= ~bit;
    }
    for (uint16_t work = cs->idxmap & cpu->neg.tlb.c.dirty; work != 0; work &= work - 1) {
        CPUTLBDesc *desc = cpu->neg.tlb.d[ctz32(work)];

        for (int i = 0; i < ARRAY_SIZE(desc->used); i++) {
            for (uint64_t used = desc->used[i]; used; used &= used - 1) {
                size_t group = i * 64 + ctz64(used);
                CPUTLBGroup *g = &desc->group[group];

                for (uint64_t u = g->used & g->global; u; u &= u - 1) {
                    cs->owner[(desc->check[(group << TLB_GROUP_BITS) + ctz64(u)].page >> TARGET_PAGE_BITS) % TLB_OWNERS] |= bit;
                }
            }
        }
    }
}

/* The current address space has not been in use while @n pages were forgotten one by one. */
static void tlb_forget_gone(CPUState *cpu, unsigned n)
{
    CPUTLBCommon *c = &cpu->neg.tlb.c;
    CPUTLBContexts *cs = c->ctxs;

    qemu_spin_lock(&c->lock);
    for (unsigned k = 0; k < n; k++) {
        vaddr page = cs->cur->gone[k];

        for (uint16_t work = cs->idxmap & c->dirty & (page >> 63 ? cs->high : -1); work != 0; work &= work - 1) {
            int i = ctz32(work);

            tlb_flush_page_locked(cpu->neg.tlb.d[i], &cpu->neg.tlb.f[TLB_F(i)], page);
        }
        tlb_page_disown(cpu, page);
    }
    qemu_spin_unlock(&c->lock);
    for (unsigned k = 0; k < n; k++) {
        vaddr page = cs->cur->gone[k];
"""), ("""    bool empty = false, fresh, all = false;
    uint64_t gone = 0;
""", """    bool empty = false, fresh, all = false, missed = false;
    unsigned gone = 0;
"""), ("""        cur->gone_seen = cs->nb_gone;
        gone = cs->nb_gone - next->gone_seen;
        next->check |= gone > TLB_GONE;
        keep &= !next->check;
""", """        gone = next->nb_gone;
        next->nb_gone = 0;
        missed = next->missed;
        next->missed = false;
        keep &= !next->check;
"""), ("""        tlb_recheck_locked(cpu, idxmap, all);
        qemu_spin_unlock(&c->lock);
        if (next == cur) {
""", """        tlb_recheck_locked(cpu, idxmap, all);
        qemu_spin_unlock(&c->lock);
        if (missed) {
            tlb_pages_own(cpu);
        }
        if (next == cur) {
"""), ("""static void tlb_flush_page_contexts(CPUState *cpu, vaddr addr,
                                    uint16_t idxmap, bool all)
{
""", """/* @others: 0: only the current address space, 1: all that have it as a page that is the same for all, 2: all */
static void tlb_flush_page_contexts(CPUState *cpu, vaddr addr,
                                    uint16_t idxmap, int others)
{
"""), ("""    if (all) {
        /* Only the tables that each address space has for itself (a few of the lowest bits) */
        cs->gone[cs->nb_gone++ % TLB_GONE] = (addr & TARGET_PAGE_MASK) | (idxmap & cs->idxmap & ~TARGET_PAGE_MASK);
    }
    qemu_spin_unlock(&cpu->neg.tlb.c.lock);
""", """    if (others == 1) {
        tlb_page_disown(cpu, addr);
        tlb_page_gone(&cpu->neg.tlb.c, addr);
    }
    for (int i = 0; others == 2 && i < TLB_NB_CTX; i++) {
        cs->ctx[i].stale = &cs->ctx[i] != cs->cur;      /* the page tables can be the same as before */
    }
    qemu_spin_unlock(&cpu->neg.tlb.c.lock);
"""), ("""    tlb_flush_page_contexts(cpu, addr, idxmap, addr >> 63 ? !cs->idxmap || cs->high & cs->idxmap : cs->global_low);
""", """    tlb_flush_page_contexts(cpu, addr, idxmap, addr >> 63 ? !cs->idxmap || (cs->high & cs->idxmap) : cs->global_low);
"""), ("""    tlb_flush_page_contexts(cpu, addr, idxmap, true);
""", """    tlb_flush_page_contexts(cpu, addr, idxmap, 2);
"""), ("""    } else if (full->scope == TLB_SCOPE_GLOBAL && !(addr_page >> 63)) {
        cs->global_low = true;
    }
""", """    } else {
        if (full->scope == TLB_SCOPE_GLOBAL && !(addr_page >> 63)) {
            cs->global_low = true;
        }
        if (full->scope != TLB_SCOPE_USER && (!cs->idxmap || (cs->idxmap >> mmu_idx & 1))) {
            tlb_page_own(cs, addr_page, full);
        }
    }
"""), ("""    tlb_walk_flush(cpu, false);
    qemu_spin_lock(&c->lock);
    if (cs->nonglobal_code || cs->nonglobal) {
""", """    tlb_walk_flush(cpu, false);
    c->gone_all++;
    qemu_spin_lock(&c->lock);
    if (cs->nonglobal_code || cs->nonglobal) {
""")])

sub("accel/tcg/cputlb.c", [("""    k = (tb_jc_private_slots >> slot) & 1 ? &cs->cur->code : tlb_code_global(cpu, page) ? &cs->kernel_code : &cs->session_code;
""", """    if ((tb_jc_private_slots >> slot) & 1) {
        k = &cs->cur->code;
        if (unlikely(page >> 63 || cs->global_low) && tlb_code_global(cpu, page)) {
            cs->tell_all = true;
        }
    } else {
        k = tlb_code_global(cpu, page) ? &cs->kernel_code : &cs->session_code;
    }
""")])

sub("accel/tcg/cputlb.c", [("""    uint16_t round;             /* see tlb_recheck_locked() */
""", """    uint16_t round;             /* see tlb_recheck_locked() */
    uint16_t turn;
    int64_t turned;
"""), ("""#define TLB_TURN 20
""", """#define TLB_TURN 20
#define TLB_TURN_TICKS 100000000        /* and not more often than this: 27 to 45 ms */
"""), ("""    unsigned round = cpu->neg.tlb.c.ctxs->cur->round++;
    uint64_t turn = round % TLB_TURN ? 0 : 0xfull << 4 * (round / TLB_TURN % 16);
""", """    CPUTLBContext *cur = cpu->neg.tlb.c.ctxs->cur;
    unsigned round = cur->round++;
    uint64_t turn = 0;

    if (round % TLB_TURN == 0 && cpu_get_host_ticks() - cur->turned > TLB_TURN_TICKS) {
        turn = 0xfull << 4 * (cur->turn++ % 16);
        cur->turned = cpu_get_host_ticks();
    }
""")])

sub("target/i386/tcg/system/excp_helper.c", [("""    static uint64_t last[10];
    static int64_t then;
    uint64_t n[10] = { 0 }, d[10];
""", """    static uint64_t last[13];
    static int64_t then;
    uint64_t n[13] = { 0 }, d[13];
"""), ("""        n[5] += c->unknown;
""", """        n[5] += c->unknown;
        n[10] += c->gone_one;
        n[11] += c->gone_told;
        n[12] += c->gone_all;
"""), ("""    for (int i = 0; i < 10; i++) {
        d[i] = n[i] - last[i];
""", """    for (int i = 0; i < ARRAY_SIZE(n); i++) {
        d[i] = n[i] - last[i];
"""), ("""%.0f/s to one that was not known (%.0f ticks)\\n",
""", """%.0f/s to one that was not known (%.0f ticks); "
                "%.0f pages of all forgotten/s (%.0f tables told), %.0f times/s all of them\\n",
"""), ("""d[5] / sec, d[9] ? (double)d[7] / d[9] : 0);
""", """d[5] / sec, d[9] ? (double)d[7] / d[9] : 0,
                d[10] / sec, d[11] / sec, d[12] / sec);
""")])
