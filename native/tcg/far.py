#!/usr/bin/env python3
"""far.py <qemu-src> (after fetch.py): pages of programs stay usable when their entry of the TLB is needed for another one.

A big game with 32 bits uses 1 to 3 GB of addresses.  The table of the TLB has 2^17 places at most, one for each page of 512 MB, so two
to six pages share a place, and one pushes out the other one again and again: 60 % of all addresses that were looked up in his games
(130 000 per second, 1.7 us for each one on the Xbox) had been pushed out before, and nothing about them had changed.

Generated code does not need the TLB for its data: it reads the flat tables (flat.py), which have a slot for each page of the program.
A slot had to be emptied together with the entry only because nobody would have known about it when the page changes.  Now such pages
are kept in groups of 64 neighbours (accel/tcg/far.c.inc) with what the page tables said about them, 8 bytes for each page and not 120:

  - INVLPG and the like take a page out of its group,
  - the comparison with the page tables after a change of the address space looks at these groups, too, 64 pages at once,
  - when nobody may write to a page directly any more (there is code in it, or the screen wants to know what has changed), the list of
    who may write to a page has the lowest 17 bits of its address: that is the number of the bucket and of the page in its group,
  - what empties a table empties its groups.

At most 4096 groups for each table, the oldest one goes first; and fewer if the comparisons happen so often that they would take more
than a twentieth of the time.

UWP_FAR=0 switches it off; UWP_TLB_BITS=6...17 gives all tables that many places, for tests.
"""
import os
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("far.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("far: %s OK" % path)


FAR_C = r'''/*
 * far.c.inc - pages of programs that generated code still finds although their entry of the TLB was needed for other ones
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * See native/tcg/far.py.  The flat tables have the page; here is only who has to be told when it changes.  As for the entries of the
 * TLB: changes only with the lock of the TLB, by the virtual CPU itself (only the marks for writing are taken away by others, too).
 */
#define FAR_BUCKETS     2048    /* by the lowest bits of the address, as in tlb_writers */
#define FAR_BLOCK       64      /* so many groups get their memory at once: 37 KB */
#define FAR_BLOCKS      64
#define FAR_GROUPS      (FAR_BLOCK * FAR_BLOCKS)
/* To compare a group takes 200 to 400 ticks: more than one for so many ticks is too much. */
#define FAR_TICKS       6000

QEMU_BUILD_BUG_ON(FAR_BUCKETS * 64 != (TLB_WRITER_PLACE >> 1) + 1);

typedef struct FarHead {
    uint64_t region;            /* the address >> 18 */
    uint64_t rd, wr;            /* the pages with a slot in the table for reads, and for writes */
    uint32_t next;              /* the next one in the same bucket, or the next one that is free; 0: no more */
} FarHead;

typedef struct FarBlock {
    FarHead head[FAR_BLOCK];
    CPUTLBGroup group[FAR_BLOCK];
} FarBlock;

struct CPUTLBFar {
    uint16_t first[FAR_BUCKETS];
    uint64_t any[FAR_GROUPS / 64 + 1];      /* the groups that are in use */
    unsigned n;                 /* only 1...n have ever been in use */
    unsigned count;             /* in use now */
    unsigned free;              /* list of those that are not in use any more */
    unsigned hand;              /* the last one that had to go for another one */
    unsigned blocks;
    bool want;                  /* one more block would be used */
    int64_t credit, then;       /* how many comparisons are all right, see far_recheck_locked() */
    FarBlock *block[FAR_BLOCKS];
};

static bool far_on = true;
static unsigned far_first = CPU_VTLB_SIZE;  /* so many entries have to go before anything is kept */
static int tlb_start_bits = CPU_TLB_DYN_DEFAULT_BITS, tlb_most_bits = CPU_TLB_DYN_MAX_BITS;

static void far_init(void)
{
    const char *s = getenv("UWP_FAR");

    far_on = !(s && s[0] == '0');
    s = getenv("UWP_TLB_BITS");
    if (s) {
        tlb_start_bits = tlb_most_bits = MIN(MAX(atoi(s), TLB_GROUP_BITS), CPU_TLB_DYN_MAX_BITS);
        far_first = 0;
    }
}

static inline FarHead *far_head(const CPUTLBFar *fars, unsigned n)
{
    return &fars->block[(n - 1) / FAR_BLOCK]->head[(n - 1) % FAR_BLOCK];
}

static inline CPUTLBGroup *far_group(const CPUTLBFar *fars, unsigned n)
{
    return &fars->block[(n - 1) / FAR_BLOCK]->group[(n - 1) % FAR_BLOCK];
}

static inline unsigned far_find(const CPUTLBFar *fars, uint64_t region)
{
    unsigned n = fars->first[region % FAR_BUCKETS];

    while (n && far_head(fars, n)->region != region) {
        n = far_head(fars, n)->next;
    }
    return n;
}

/* Group @n has no pages any more. */
static void far_release(CPUTLBFar *fars, unsigned n)
{
    FarHead *h = far_head(fars, n);
    unsigned before = 0, k = fars->first[h->region % FAR_BUCKETS];

    while (k != n) {
        before = k;
        k = far_head(fars, k)->next;
    }
    if (before) {
        far_head(fars, before)->next = h->next;
    } else {
        fars->first[h->region % FAR_BUCKETS] = h->next;
    }
    h->next = fars->free;
    fars->free = n;
    fars->any[n / 64] &= ~(1ull << (n % 64));
    fars->count--;
}

/* Generated code does not find these pages any more. */
static void far_empty(CPUTLBDesc *desc, FarHead *h, uint64_t which)
{
    int64_t first = h->region << TLB_GROUP_BITS;

    for (uint64_t u = h->rd & which; u; u &= u - 1) {
        qatomic_set(&desc->flat[0][first + ctz64(u)], flat_none(first + ctz64(u)));
    }
    for (uint64_t u = h->wr & which; u; u &= u - 1) {
        qatomic_set(&desc->flat[1][first + ctz64(u)], flat_none(first + ctz64(u)));
    }
    h->rd &= ~which;
    h->wr &= ~which;
}

static void far_gone_locked(CPUTLBDesc *desc, unsigned n, uint64_t which)
{
    FarHead *h = far_head(desc->fars, n);

    far_empty(desc, h, which);
    if (!(h->rd | h->wr)) {
        far_release(desc->fars, n);
    }
}

/* All pages in @page...@page | ~@mask */
static void far_drop_locked(CPUTLBDesc *desc, vaddr page, vaddr mask)
{
    CPUTLBFar *fars = desc->fars;
    uint64_t region = page >> (TARGET_PAGE_BITS + TLB_GROUP_BITS);
    unsigned n;

    if (likely(mask == -1)) {
        n = far_find(fars, region);
        if (n) {
            uint64_t bit = 1ull << ((page >> TARGET_PAGE_BITS) % 64);

            if ((far_head(fars, n)->rd | far_head(fars, n)->wr) & bit) {
                far_gone_locked(desc, n, bit);
            }
        }
        return;
    }
    for (int i = 0; i < ARRAY_SIZE(fars->any); i++) {
        for (uint64_t any = fars->any[i]; any; any &= any - 1) {
            n = i * 64 + ctz64(any);
            if (!((far_head(fars, n)->region ^ region) & (mask >> (TARGET_PAGE_BITS + TLB_GROUP_BITS)))) {
                far_gone_locked(desc, n, -1);
            }
        }
    }
}

static void far_clear_locked(CPUTLBDesc *desc)
{
    CPUTLBFar *fars = desc->fars;

    if (!fars->n) {
        return;
    }
    for (int i = 0; i < ARRAY_SIZE(fars->any); i++) {
        for (uint64_t any = fars->any[i]; any; any &= any - 1) {
            far_empty(desc, far_head(fars, i * 64 + ctz64(any)), -1);
        }
        fars->any[i] = 0;
    }
    memset(fars->first, 0, sizeof(fars->first));
    fars->n = fars->count = fars->free = fars->hand = 0;
}

/* The oldest group goes (nearly: those that were free are used first). */
static void far_oldest_locked(CPUTLBDesc *desc)
{
    CPUTLBFar *fars = desc->fars;

    do {
        fars->hand = fars->hand % fars->n + 1;
    } while (!(fars->any[fars->hand / 64] >> (fars->hand % 64) & 1));
    far_gone_locked(desc, fars->hand, -1);
}

/* The entry @te goes.  True: generated code still finds its page. */
static bool far_keep_locked(CPUTLBDesc *desc, const CPUTLBEntry *te, const CPUTLBEntryFull *full)
{
    CPUTLBFar *fars = desc->fars;
    bool rd = flat_entry_ok(te, te->addr_read), wr = flat_entry_ok(te, te->addr_write);
    uint64_t page = rd ? te->addr_read : te->addr_write, region = page >> TLB_GROUP_BITS, bit = 1ull << (page % 64);
    CPUTLBGroup *g;
    FarHead *h;
    unsigned n;

    if (!fars || !(rd | wr) || !full->extra.x86.plain || full->scope != TLB_SCOPE_USER || page >= FLAT_HALF) {
        return false;
    }
    n = far_find(fars, region);
    if (!n) {
        if (!fars->free && fars->n == fars->blocks * FAR_BLOCK) {
            fars->want = fars->blocks < FAR_BLOCKS;
            if (!fars->n) {
                return false;
            }
            far_oldest_locked(desc);
        }
        n = fars->free;
        if (n) {
            fars->free = far_head(fars, n)->next;
        } else {
            n = ++fars->n;
        }
        h = far_head(fars, n);
        h->region = region;
        h->rd = h->wr = 0;
        h->next = fars->first[region % FAR_BUCKETS];
        fars->first[region % FAR_BUCKETS] = n;
        fars->any[n / 64] |= 1ull << (n % 64);
        fars->count++;
        g = far_group(fars, n);
        g->region = region;
        g->global = g->rights = 0;
    }
    h = far_head(fars, n);
    g = far_group(fars, n);
    g->pte[page % 64] = full->extra.x86.pte;
    g->rights |= full->extra.x86.bits & TLB_CHECK_RIGHTS;
    h->rd = rd ? h->rd | bit : h->rd & ~bit;
    h->wr = wr ? h->wr | bit : h->wr & ~bit;
    return true;
}

/* Compare a group with the page tables.  @turn: these pages go, whatever they are. */
static void far_recheck_group_locked(CPUState *cpu, CPUTLBDesc *desc, unsigned n, uint64_t turn)
{
    FarHead *h = far_head(desc->fars, n);
    CPUTLBGroup *g = far_group(desc->fars, n);
    uint64_t differ;

    g->used = h->rd | h->wr;
    if (unlikely(!g->used)) {
        far_release(desc->fars, n);
        return;
    }
    cpu->neg.tlb.c.compared += ctpop64(g->used);
    if (unlikely(!x86_recheck_group(cpu, g, &differ))) {
        differ = -1;
    }
    differ = g->used & (differ | turn);
    if (differ) {
        far_gone_locked(desc, n, differ);
    }
}

/* All of them, see tlb_recheck_locked() */
static void far_recheck_locked(CPUState *cpu, CPUTLBDesc *desc, uint64_t turn)
{
    CPUTLBFar *fars = desc->fars;
    int64_t now = cpu_get_host_ticks();

    fars->credit = MIN(fars->credit + (now - fars->then) / FAR_TICKS, 2 * FAR_GROUPS);
    fars->then = now;
    while (fars->count && fars->count > MAX(fars->credit, 16)) {
        far_oldest_locked(desc);
    }
    fars->credit -= fars->count;

    for (int i = 0; i < ARRAY_SIZE(fars->any); i++) {
        for (uint64_t any = fars->any[i]; any; any &= any - 1) {
            far_recheck_group_locked(cpu, desc, i * 64 + ctz64(any), turn);
        }
    }
}

/* Nobody may write directly to @length bytes from @start of the host's memory on.  @which: the pages in question */
static void far_reset_group_locked(CPUTLBDesc *desc, unsigned n, uint64_t which, uintptr_t start, uintptr_t length, bool note)
{
    FarHead *h = far_head(desc->fars, n);
    int64_t first = h->region << TLB_GROUP_BITS;

    for (uint64_t u = h->wr & which; u; u &= u - 1) {
        int64_t page = first + ctz64(u);
        uintptr_t host = qatomic_read(&desc->flat[1][page]) + ((uintptr_t)page << TARGET_PAGE_BITS);

        if (host - start < length) {
            qatomic_set(&desc->flat[1][page], flat_none(page));
            h->wr &= ~(u & -u);
        } else if (note && host - ram_gapped_start < ram_gapped_size) {
            tlb_wr_add(desc, host);
        }
    }
    /* A group without pages is left to its virtual CPU. */
}

static void far_reset_all_locked(CPUTLBDesc *desc, uintptr_t start, uintptr_t length)
{
    CPUTLBFar *fars = desc->fars;

    for (int i = 0; i < ARRAY_SIZE(fars->any); i++) {
        for (uint64_t any = fars->any[i]; any; any &= any - 1) {
            far_reset_group_locked(desc, i * 64 + ctz64(any), -1, start, length, true);
        }
    }
}

/* The same if the lowest bits of the address are known: @rec is from tlb_writers. */
static void far_reset_places_locked(CPUTLBDesc *desc, uint64_t rec, uintptr_t start, uintptr_t length)
{
    CPUTLBFar *fars = desc->fars;

    for (rec >>= TLB_WRITER_FIRST; rec; rec >>= TLB_WRITER_BITS) {
        uint64_t place = (rec & TLB_WRITER_PLACE) - 1;

        for (unsigned n = fars->first[place / 64 % FAR_BUCKETS]; n; n = far_head(fars, n)->next) {
            far_reset_group_locked(desc, n, 1ull << (place % 64), start, length, false);
        }
    }
}

/* Before a new entry, without the lock: is there room for the pages that have to go? */
static void far_more(CPUState *cpu, CPUTLBDesc *desc)
{
    CPUTLBFar *fars = desc->fars;
    FarBlock *b;

    if (!fars) {
        fars = g_try_new0(CPUTLBFar, 1);
        if (!fars) {
            return;
        }
        fars->then = cpu_get_host_ticks();
        UWP_MEM_ADD(TLB, sizeof(*fars));
        qemu_spin_lock(&cpu->neg.tlb.c.lock);
        desc->fars = fars;
        qemu_spin_unlock(&cpu->neg.tlb.c.lock);
    }
    fars->want = false;
    if (fars->blocks == FAR_BLOCKS || (fars->blocks && uwp_memory_left() < 150)) {
        return;
    }
    b = g_try_new(FarBlock, 1);
    if (b) {
        UWP_MEM_ADD(TLB, sizeof(*b));
        fars->block[fars->blocks] = b;
        qatomic_store_release(&fars->blocks, fars->blocks + 1);
    }
}

/* The table is empty, and for another program now. */
static void far_free(CPUState *cpu, CPUTLBDesc *desc)
{
    CPUTLBFar *fars = desc->fars;

    if (!fars) {
        return;
    }
    qemu_spin_lock(&cpu->neg.tlb.c.lock);
    far_clear_locked(desc);
    desc->fars = NULL;
    qemu_spin_unlock(&cpu->neg.tlb.c.lock);
    for (unsigned i = 0; i < fars->blocks; i++) {
        g_free(fars->block[i]);
    }
    UWP_MEM_ADD(TLB, -(int64_t)(sizeof(*fars) + fars->blocks * sizeof(FarBlock)));
    g_free(fars);
}
'''

open(ROOT + "accel/tcg/far.c.inc", "w").write(FAR_C)
print("far: accel/tcg/far.c.inc OK")

sub("include/hw/core/cpu.h", [("""    /* One bit for the host pages that entries may allow to write to directly: see tlb_wr_hash() */
#define TLB_WR_BITS 14
""", """    struct CPUTLBFar *fars;      /* pages that generated code finds without an entry: see far.c.inc */
    /* One bit for the host pages that entries may allow to write to directly: see tlb_wr_hash() */
#define TLB_WR_BITS 14
"""), ("""    uint64_t pushed_low, pushed_kernel;         /* of @pushed: programs with 32 bits (below 4 GB), the kernel */
""", """    uint64_t pushed_low, pushed_kernel;         /* of @pushed: programs with 32 bits (below 4 GB), the kernel */
    uint64_t kept;              /* entries that had to go, but generated code still finds their page: see far.c.inc */
""")])

sub("accel/tcg/cputlb.c", [("""#include "flat.c.inc"
""", """#include "flat.c.inc"

typedef struct CPUTLBFar CPUTLBFar;
#include "far.c.inc"
"""), ("""static void tlb_mmu_flush_locked(CPUTLBDesc *desc, CPUTLBDescFast *fast)
{
""", """static void tlb_mmu_flush_locked(CPUTLBDesc *desc, CPUTLBDescFast *fast)
{
    if (desc->fars) {
        far_clear_locked(desc);
    }
"""), ("""    void *full = desc->fulltlb, *check = desc->check;

    if (tlb_n_entries(fast) <= 1 << CPU_TLB_DYN_DEFAULT_BITS ||
        !tlb_mmu_try_alloc(&tmp, &new, 1 << CPU_TLB_DYN_DEFAULT_BITS)) {
""", """    void *full = desc->fulltlb, *check = desc->check;

    far_free(cpu, desc);
    if (tlb_n_entries(fast) <= 1 << tlb_start_bits ||
        !tlb_mmu_try_alloc(&tmp, &new, 1 << tlb_start_bits)) {
"""), ("""    tlb_mmu_alloc(desc, fast, 1 << CPU_TLB_DYN_DEFAULT_BITS);
""", """    tlb_mmu_alloc(desc, fast, 1 << tlb_start_bits);
"""), ("""    /* Everything about the memory of the guest is known now. */
    tlb_flat_init();
""", """    /* Everything about the memory of the guest is known now. */
    tlb_flat_init();
    far_init();
"""), ("""    for (i = 0; i < NB_MMU_MODES; i++) {
        g_free(cpu->neg.tlb.f[TLB_F(i)].table);
""", """    for (i = 0; i < NB_MMU_MODES; i++) {
        far_free(cpu, cpu->neg.tlb.d[i]);
        g_free(cpu->neg.tlb.f[TLB_F(i)].table);
"""), ("""            if ((cs->idxmap >> i) & 1) {
                g_free(ctx->f[i].table);
""", """            if ((cs->idxmap >> i) & 1) {
                far_free(cpu, &ctx->d[i]);
                g_free(ctx->f[i].table);
"""), ("""                    for (g->used = g->global; left; left &= left - 1) {
                        const CPUTLBCheck *k = &desc->check[first + ctz64(left)];

                        tlb_set_group(desc, first + ctz64(left), k->page, k->pte, x86_check_is_plain(k->page, k->pte), false);
                    }
                }
            }
        }
""", """                    for (g->used = g->global; left; left &= left - 1) {
                        const CPUTLBCheck *k = &desc->check[first + ctz64(left)];

                        tlb_set_group(desc, first + ctz64(left), k->page, k->pte, x86_check_is_plain(k->page, k->pte), false);
                    }
                }
            }
        }
        if (desc->fars && desc->fars->count) {
            far_recheck_locked(cpu, desc, turn);
        }
"""), ("""    memset(desc->vtable, -1, sizeof(desc->vtable));
    desc->vindex = 0;
    for (int i = 0; i < ARRAY_SIZE(desc->local); i++) {
""", """    memset(desc->vtable, -1, sizeof(desc->vtable));
    desc->vindex = 0;
    if (desc->fars) {
        far_clear_locked(desc);
    }
    for (int i = 0; i < ARRAY_SIZE(desc->local); i++) {
"""), ("""    for (k = 0; k < CPU_VTLB_SIZE; k++) {
        tlb_flush_entry_mask_locked(d, &d->vtable[k], page, mask);
    }
""", """    for (k = 0; k < CPU_VTLB_SIZE; k++) {
        tlb_flush_entry_mask_locked(d, &d->vtable[k], page, mask);
    }
    if (d->fars) {
        far_drop_locked(d, page, mask);
    }
"""), ("""        tlb_reset_dirty_range_locked(desc, &desc->vtable[i], start, length);
        tlb_wr_keep(desc, &desc->vtable[i]);
    }
""", """        tlb_reset_dirty_range_locked(desc, &desc->vtable[i], start, length);
        tlb_wr_keep(desc, &desc->vtable[i]);
    }
    if (desc->fars) {
        far_reset_all_locked(desc, start, length);
    }
"""), ("""    size_t mask = tlb_n_entries(fast) - 1;

    for (rec >>= TLB_WRITER_FIRST; rec; rec >>= TLB_WRITER_BITS) {
""", """    size_t mask = tlb_n_entries(fast) - 1;

    if (desc->fars) {
        far_reset_places_locked(desc, rec, start, length);
    }
    for (rec >>= TLB_WRITER_FIRST; rec; rec >>= TLB_WRITER_BITS) {
"""), ("""            tlb_n_entries(&tlb->f[TLB_F(mmu_idx)]) < 1 << CPU_TLB_DYN_MAX_BITS) {
            tlb_mmu_grow(cpu, desc, &tlb->f[TLB_F(mmu_idx)]);
        }
        desc->n_evicted = 0;
        desc->evicted_since = now;
    }
""", """            tlb_n_entries(&tlb->f[TLB_F(mmu_idx)]) < 1 << tlb_most_bits) {
            tlb_mmu_grow(cpu, desc, &tlb->f[TLB_F(mmu_idx)]);
        }
        desc->n_evicted = 0;
        desc->evicted_since = now;
    }
    if (desc->fars ? desc->fars->want : far_on && (mmu_idx == 2 || mmu_idx == 3) && desc->flat[0] && desc->n_evicted > far_first) {
        far_more(cpu, desc);
    }
"""), ("""        /* Evict the old entry into the victim tlb.  */
        flat_drop_both_locked(desc, tv);
""", """        /* Evict the old entry into the victim tlb.  */
        if (far_keep_locked(desc, tv, &desc->vfulltlb[vidx])) {
            tlb->c.kept++;
        } else {
            flat_drop_both_locked(desc, tv);
        }
""")])

s = open(ROOT + "target/i386/tcg/system/excp_helper.c").read()
for a, b in (("""    static uint64_t last[17];
    static int64_t then;
    uint64_t n[17] = { 0 }, d[17];
""", """    static uint64_t last[18];
    static int64_t then;
    uint64_t n[18] = { 0 }, d[18];
"""), ("""        n[16] += c->pushed_kernel;
""", """        n[16] += c->pushed_kernel;
        n[17] += c->kept;
"""), ("""%.0f pushed out/s (%.0f of programs with 32 bits, %.0f of the kernel), """,
       """%.0f pushed out/s (%.0f of programs with 32 bits, %.0f of the kernel; %.0f can still be used), """),
             ("""(n[1] - last[1]) / sec, d[15] / sec, d[16] / sec,
""", """(n[1] - last[1]) / sec, d[15] / sec, d[16] / sec, d[17] / sec,
""")):
    if s.count(a) != 1:
        sys.exit("far.py: excp_helper.c: found %d of:\n%s" % (s.count(a), a))
    s = s.replace(a, b)
open(ROOT + "target/i386/tcg/system/excp_helper.c", "w").write(s)
print("far: the log OK")
