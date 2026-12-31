#!/usr/bin/env python3
"""forget.py <qemu-src> (after globals.py): one address that the system wants to be forgotten (INVLPG).

Windows forgets addresses one by one: each page of memory that a program gives back, each buffer of a driver.  That took 1.3 us:

1. If a program or the kernel uses large pages, all 1024 places that a large page may have in the table were searched - and not only
   for addresses in large pages, but for all in the area around them, which is half of the kernel's addresses.  Now a filter says
   whether there has been a large page at this address.
2. Addresses of the kernel were searched in the tables of the 15 other programs, too, and those are seldom in the cache of the CPU.
   Now they are written down, and a table follows when its program goes on.  If it has missed more than 128 of them, it is
   compared with the page tables as a whole.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("forget.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("forget: %s OK" % path)


sub("include/hw/core/cpu.h", [("""    vaddr large_page_addr;
    vaddr large_page_mask;
""", """    vaddr large_page_addr;
    vaddr large_page_mask;
    /* A filter for the parts of 4 MB (TLB_LARGE_PAGE_BITS) with large pages in this region: see tlb_large_hash() */
#define TLB_LARGE_FILTER_BITS 10
    uint64_t large[1 << (TLB_LARGE_FILTER_BITS - 6)];
""")])

sub("accel/tcg/cputlb.c", [("""    bool stale;                 /* flush the TLB before use */
""", """    uint64_t gone_seen;         /* see CPUTLBContexts.gone, unless current */
    bool stale;                 /* flush the TLB before use */
"""), ("""    CPUTLBCode session_code;    /* the same, pages that are not global */
""", """    CPUTLBCode session_code;    /* the same, pages that are not global */
    /*
     * Pages that were forgotten one by one, and for which tables: the other address spaces
     * follow when they are used again (tlb_forget_gone).
     */
#define TLB_GONE 128
    uint64_t nb_gone;
    uint64_t gone[TLB_GONE];
"""), ("""static void tlb_mmu_flush_locked(CPUTLBDesc *desc, CPUTLBDescFast *fast)
{
""", """static inline uint32_t tlb_large_hash(vaddr page)
{
    return (uint32_t)(page >> TLB_LARGE_PAGE_BITS) * 0x9E3779B1u >> (32 - TLB_LARGE_FILTER_BITS);
}

static void tlb_mmu_flush_locked(CPUTLBDesc *desc, CPUTLBDescFast *fast)
{
    if (desc->large_page_mask != -1) {
        memset(desc->large, 0, sizeof(desc->large));
    }
"""), ("""        return;
    }

    if (lp_addr == (vaddr)-1) {
""", """        return;
    }
    desc->large[tlb_large_hash(addr) / 64] |= 1ull << (tlb_large_hash(addr) % 64);

    if (lp_addr == (vaddr)-1) {
"""), ("""    } else if ((page & desc->large_page_mask) == desc->large_page_addr) {
        tlb_flush_large_page_locked(desc, fast, page);
""", """    } else if ((page & desc->large_page_mask) == desc->large_page_addr &&
               (desc->large[tlb_large_hash(page) / 64] >> (tlb_large_hash(page) % 64) & 1)) {
        tlb_flush_large_page_locked(desc, fast, page);
"""), ("""    for (work = idxmap & cpu->neg.tlb.c.dirty; work != 0; work &= work - 1) {
        int i = ctz32(work);

        tlb_flush_page_locked(cpu->neg.tlb.d[i], &cpu->neg.tlb.f[TLB_F(i)], addr);
    }
    for (int j = 0; all && j < TLB_NB_CTX; j++) {
        CPUTLBContext *ctx = &cs->ctx[j];

        if (!ctx->used || ctx->stale || ctx == cs->cur) {
            continue;
        }
        for (work = idxmap & ctx->dirty; work != 0; work &= work - 1) {
            int i = ctz32(work);

            tlb_flush_page_locked(&ctx->d[i], &ctx->f[i], addr);
        }
    }
    qemu_spin_unlock(&cpu->neg.tlb.c.lock);
""", """    for (work = idxmap & cpu->neg.tlb.c.dirty & (addr >> 63 ? cs->high : -1); work != 0; work &= work - 1) {
        int i = ctz32(work);

        tlb_flush_page_locked(cpu->neg.tlb.d[i], &cpu->neg.tlb.f[TLB_F(i)], addr);
    }
    if (all) {
        /* Only the tables that each address space has for itself (a few of the lowest bits) */
        cs->gone[cs->nb_gone++ % TLB_GONE] = (addr & TARGET_PAGE_MASK) | (idxmap & cs->idxmap & ~TARGET_PAGE_MASK);
    }
    qemu_spin_unlock(&cpu->neg.tlb.c.lock);
"""), ("""    for (int i = 0; all && i < TLB_NB_CTX; i++) {
        CPUTLBContext *ctx = &cs->ctx[i];

        if (ctx->used && ctx != cs->cur && !ctx->stale && !ctx->jc_stale) {
            if (unlikely(tlb_code_is_big(&ctx->code, page))) {
                ctx->jc_stale = true;
                continue;
            }
            for (uint32_t m = tb_jc_private_slots; m; m &= m - 1) {
                if (ctx->jc[ctz32(m)]) {
                    tb_jc_clear_page(ctx->jc[ctz32(m)], page);
                }
            }
        }
    }
}
""", """}
"""), ("""static void tlb_flush_page_jmp_cache(CPUState *cpu, vaddr page, bool all)
{
""", """static void tlb_flush_page_jmp_cache(CPUState *cpu, vaddr page)
{
"""), ("""    tlb_flush_page_jmp_cache(cpu, addr, all);
}
""", """    tlb_flush_page_jmp_cache(cpu, addr);
}
"""), ("""void tlb_switch_context(CPUState *cpu, uint32_t tag, bool keep, uint64_t from,
                        uint64_t root, uint16_t idxmap)
{
""", """static void tlb_flush_page_locked(CPUTLBDesc *desc, CPUTLBDescFast *fast, vaddr page);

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

        if (unlikely(tlb_code_is_big(&cs->cur->code, page))) {
            tlb_clear_jmp_cache(cpu, true);
            break;
        }
        for (uint32_t m = tb_jc_private_slots; m; m &= m - 1) {
            CPUJumpCache *jc = cpu->tb_jmp_cache[ctz32(m)];

            if (jc != tb_jc_none) {
                tb_jc_clear_page(jc, page);
            }
        }
    }
}

void tlb_switch_context(CPUState *cpu, uint32_t tag, bool keep, uint64_t from,
                        uint64_t root, uint16_t idxmap)
{
"""), ("""    bool empty = false, fresh, all = false;
    uint16_t work;
""", """    bool empty = false, fresh, all = false;
    uint64_t gone = 0;
    uint16_t work;
"""), ("""        keep &= !next->check;
        all = next->check;
""", """        cur->gone_seen = cs->nb_gone;
        gone = cs->nb_gone - next->gone_seen;
        next->check |= gone > TLB_GONE;
        keep &= !next->check;
        all = next->check;
"""), ("""        empty |= !tlb_keep_on(cpu);
    }
""", """        empty |= !tlb_keep_on(cpu);
    }
    if (gone && !empty && !all) {
        tlb_forget_gone(cpu, gone);
    }
""")])
