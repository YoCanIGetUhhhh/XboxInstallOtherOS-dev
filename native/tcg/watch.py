#!/usr/bin/env python3
"""watch.py <qemu-src> (after far.py): Windows changes between programs without comparing all addresses with the page tables.

Windows without numbers for its address spaces (PCID) says with each change: forget all addresses that are not the same for all programs.
The engine keeps them and compares them with the page tables when the program goes on (keep.py): 1000 to 3000 entries, 15000 to 50000
ticks, 25000 to 40000 times per second when Windows is busy.  That was 40 to 70 % of a CPU, more than anything else that Windows does, and
each question from one program to another had to wait for two of them.

Hardly any of these tables has changed in the meantime.  So the engine now watches the pages that the page tables are in, as it watches
pages with code: a write to such a page takes the slow way once, and that is noted.  Each address space has a list of its tables (one for
each 2 MB in use) with the number of the watch at the time of the last comparison.  At a change of programs only the numbers are compared,
and then only the entries that come from a table with another number.

What makes it right:
  - A watch gets its number after no virtual CPU may write to the page directly any more.  A CPU can still be between its check of the address
    and the write.  So a comparison only counts when all CPUs have passed a point outside of generated code since then ("seen").
  - The numbers are never used again; what ends the protection of a page (tlb_unprotect_code()) ends its watch in the same step.
  - The pages of the upper levels are watched in the same way.  If one of them has changed, the way to each table is walked again.
  - The marks "accessed" and "dirty" that the engine itself sets do not count: an entry stays right.  (mmu_translate() says that it writes to
    each table that it looks at, also if it only finds out that a page is missing.)
  - Tables that change all the time are not watched, or only after 2, 4, 8 ... 1024 comparisons.

(Also here: a page with code that was taken away before it was compared for the first time could still be run if the level above had been
marked "no code" as well.  Found by the new test for the rights of the upper levels, native/pgo/winmem/p/wp.c.

And: if mmu_translate() had to find an address, the page tables were read a second time, to remember what they say.  If another CPU took away
a right of the same page in between, the entry had the old rights and the note said "as in the page tables now", so each comparison let it
stay: a page could still be written to or run.  For all systems, also Linux.  13 of 80 runs of wp.c with x=1 failed with build 104.)

NOT IN USE: only with UWP_WATCH=1 (and UWP_WINDOWS=1).  All tests of the tiny system pass, but the fuller Windows stopped with blue screens
(PFN_LIST_CORRUPT, KERNEL_SECURITY_CHECK_FAILURE), had wrong results, and a change of programs took 80000 to 360000 ticks instead of 20000
to 40000 (runs 53050073750 and 53050073728).  The two repairs below are always in use.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("watch.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("watch: %s OK" % path)


WATCH_C = r'''/*
 * watch.c.inc - have the page tables changed since they were compared?
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * See native/tcg/watch.py.
 */
bool tlb_watch_on;

/* Pages of the guest's memory with page tables that are watched, or were */
#define WATCH_PAGES     16384
#define WATCH_PENDING   (1ull << 63)
#define WATCH_NONE      (~0ull)
typedef struct WatchPage {
    uint64_t id;                /* 0: not watched; its number; or WATCH_PENDING: the CPUs do not know it yet */
    uint32_t page;
    uint32_t since;             /* ticks >> 20 */
    uint16_t wait;              /* so many comparisons without a watch: it changes too often */
    uint8_t level;
} WatchPage;

static WatchPage *watch_pages;
static QemuSpin watch_lock;
static uint64_t watch_clock QEMU_ALIGNED(64);

/* What the entries of an address space for 2 MB come from */
#define WATCH_TABLES    384
#define WATCH_HASH      1024
#define WATCH_UPPER     48
#define WATCH_NO_PAGE   UINT32_MAX
typedef struct WatchTable {
    uint64_t noted;             /* all entries are right for this watch; WATCH_NONE: they have to be compared */
    uint64_t maybe;             /* the same, after the comparison that is going on */
    uint32_t region;            /* the address >> 21, 27 bits */
    uint32_t page;              /* the table; WATCH_NO_PAGE: a large page, or no table any more */
    uint32_t rights;            /* of the levels above */
} WatchTable;

struct CPUTLBWatch {
    unsigned n, n_upper, n_changed, n_large;
    unsigned round;
    bool all;                   /* there are entries from unknown tables: compare everything */
    bool upper_again;           /* the list of the upper levels is not complete */
    uint16_t off;               /* so many times not used, because there are too many tables */
    struct {
        uint64_t noted;
        uint32_t page;
    } upper[WATCH_UPPER];
    uint16_t changed[WATCH_TABLES];
    uint16_t hash[WATCH_HASH];
    WatchTable t[WATCH_TABLES];
};
typedef struct CPUTLBWatch CPUTLBWatch;

static void watch_first(void)
{
    const char *s = getenv("UWP_WINDOWS"), *off = getenv("UWP_WATCH");

    if (!watch_pages && s && s[0] == '1' && off && off[0] == '1') {
        qemu_spin_init(&watch_lock);
        watch_pages = g_new0(WatchPage, WATCH_PAGES);
        tlb_watch_on = true;
    }
}

static inline WatchPage *watch_place(uint32_t page)
{
    return &watch_pages[(page * 0x9E3779B1u >> 18) % WATCH_PAGES];
}

/* A virtual CPU is outside of generated code: all its writes until now are done. */
void tlb_watch_pass(CPUState *cpu)
{
    qatomic_set(&cpu->neg.tlb.c.watch_seen, qatomic_read(&watch_clock));
}

/* It waits, and does not write anything. */
void tlb_watch_idle(CPUState *cpu)
{
    qatomic_store_release(&cpu->neg.tlb.c.watch_seen, UINT64_MAX);
}

static uint64_t watch_all_seen(CPUState *self)
{
    uint64_t seen = UINT64_MAX;
    CPUState *cpu;

    CPU_FOREACH(cpu) {
        if (cpu != self) {
            seen = MIN(seen, qatomic_load_acquire(&cpu->neg.tlb.c.watch_seen));
        }
    }
    return seen;
}

/* With watch_lock held: this page has changed, or may be written to without notice from now on. */
static void watch_end_locked(WatchPage *p)
{
    uint32_t age = (uint32_t)(cpu_get_host_ticks() >> 20) - p->since;

    /* Less than about 3 ms: do not try it again soon.  More than 100 ms: it was worth it. */
    if (age > 300) {
        p->level = 0;
    } else if (age > 30) {
        p->level -= p->level > 0;
    } else {
        p->level += p->level < 10;
    }
    p->wait = (1u << p->level) - 1;
    p->id = 0;
}

/* Something writes to this page: called before that happens. */
void tlb_watch_written(ram_addr_t addr)
{
    uint32_t page = addr >> TARGET_PAGE_BITS;
    WatchPage *p = watch_place(page);

    if (qatomic_read(&p->page) != page || !qatomic_read(&p->id)) {
        return;
    }
    qemu_spin_lock(&watch_lock);
    if (p->page == page && p->id) {
        watch_end_locked(p);
        current_cpu ? current_cpu->neg.tlb.c.watch_ends++ : 0;
    }
    qemu_spin_unlock(&watch_lock);
}

/* The page may be written to directly again.  Together with the end of the watch, or a new one could begin in between. */
static void watch_unprotect(ram_addr_t addr)
{
    uint32_t page = addr >> TARGET_PAGE_BITS;
    WatchPage *p = watch_place(page);

    qemu_spin_lock(&watch_lock);
    if (p->page == page && p->id) {
        watch_end_locked(p);
    }
    cpu_physical_memory_set_dirty_flag(addr, DIRTY_MEMORY_CODE);
    qemu_spin_unlock(&watch_lock);
}

/* The number of the watch of this page, or 0 */
static inline uint64_t watch_id(uint32_t page)
{
    const WatchPage *p = watch_place(page);
    uint64_t id = qatomic_read(&p->id);

    /* Numbers are not used again, so it is the right one if the page is. */
    smp_rmb();
    return qatomic_read(&p->page) == page ? id : 0;
}

/*
 * Before a comparison: the number of the watch if everything written before it is there to see, or WATCH_NONE.
 * Without one, begin a watch: it can be used the next time.
 */
static uint64_t watch_try(CPUState *cpu, uint32_t page, uint64_t *seen)
{
    WatchPage *p = watch_place(page);
    uint64_t id = watch_id(page), pending;

    if (id) {
        if (id & WATCH_PENDING) {
            return WATCH_NONE;
        }
        if (!*seen) {
            *seen = watch_all_seen(cpu);
        }
        return id <= *seen ? id : WATCH_NONE;
    }
    qemu_spin_lock(&watch_lock);
    if (p->page != page) {
        if (p->id) {
            /* The place is in use. */
            qemu_spin_unlock(&watch_lock);
            return WATCH_NONE;
        }
        qatomic_set(&p->page, page);
        p->level = p->wait = 0;
    }
    if (p->id || p->wait) {
        p->wait -= p->wait > 0;
        qemu_spin_unlock(&watch_lock);
        return WATCH_NONE;
    }
    pending = WATCH_PENDING | qatomic_fetch_inc(&watch_clock);
    p->since = cpu_get_host_ticks() >> 20;
    qatomic_set(&p->id, pending);
    qemu_spin_unlock(&watch_lock);

    tlb_protect_code((ram_addr_t)page << TARGET_PAGE_BITS);

    qemu_spin_lock(&watch_lock);
    if (p->page == page && p->id == pending) {
        qatomic_set(&p->id, qatomic_fetch_inc(&watch_clock) + 1);
    }
    qemu_spin_unlock(&watch_lock);
    cpu->neg.tlb.c.watch_begins++;
    return WATCH_NONE;
}

static inline uint32_t watch_region(vaddr addr)
{
    return addr >> 21 & MAKE_64BIT_MASK(0, 27);
}

static inline vaddr watch_address(uint32_t region)
{
    return (int64_t)((uint64_t)region << 37) >> 16;
}

static WatchTable *watch_find(CPUTLBWatch *w, uint32_t region, unsigned *place)
{
    unsigned h = region * 0x9E3779B1u >> 22;

    for (; w->hash[h]; h = (h + 1) % WATCH_HASH) {
        if (w->t[w->hash[h] - 1].region == region) {
            return &w->t[w->hash[h] - 1];
        }
    }
    *place = h;
    return NULL;
}

static void watch_reset(CPUTLBWatch *w)
{
    if (w) {
        if (w->n) {
            memset(w->hash, 0, sizeof(w->hash));
        }
        w->n = w->n_upper = w->n_changed = w->n_large = 0;
        w->all = w->upper_again = false;
        w->off = 0;
    }
}

/* The current address space gets an entry for this region that is not the same for all.  @page: the table it is from, or none */
static WatchTable *watch_add(CPUTLBWatch *w, uint32_t region, uint32_t page)
{
    unsigned place;
    WatchTable *t = watch_find(w, region, &place);

    if (!t) {
        if (w->n == WATCH_TABLES) {
            w->all = true;
            return NULL;
        }
        t = &w->t[w->n++];
        w->hash[place] = w->n;
        *t = (WatchTable) { .noted = WATCH_NONE, .region = region, .page = page };
        /* The way to it: the next time. */
        w->upper_again = true;
        w->n_large += page == WATCH_NO_PAGE;
    }
    return t;
}

/* Called for each new entry of the TLB: @page is the one with the last level of the page tables; WATCH_NO_PAGE: a large page. */
void tlb_watch_entry(CPUState *cpu, vaddr addr, uint32_t page)
{
    CPUTLBContext *cur = cpu->neg.tlb.c.ctxs->cur;
    CPUTLBWatch *w = cur->watch;
    WatchTable *t;

    if (unlikely(!w)) {
        w = cur->watch = g_new0(CPUTLBWatch, 1);
        UWP_MEM_ADD(TLB, sizeof(*w));
        /* There may be entries already. */
        w->all = true;
    }
    t = watch_add(w, watch_region(addr), page);
    if (likely(t && t->page == page)) {
        return;
    }
    if (t) {
        w->n_large += (page == WATCH_NO_PAGE) - (t->page == WATCH_NO_PAGE);
        t->page = page;
        t->noted = WATCH_NONE;
        w->upper_again = true;
    }
}

/* An entry from nobody knows where */
void tlb_watch_unknown(CPUState *cpu)
{
    CPUTLBWatch *w = cpu->neg.tlb.c.ctxs->cur->watch;

    if (w) {
        w->all = true;
    }
}

/* Does the address space have anything for this region? */
static bool watch_in_use(CPUState *cpu, uint16_t idxmap, uint32_t region)
{
    CPUTLBContexts *cs = cpu->neg.tlb.c.ctxs;
    uint64_t first = (uint64_t)watch_address(region) >> (TARGET_PAGE_BITS + TLB_GROUP_BITS);

    for (uint16_t work = idxmap & cpu->neg.tlb.c.dirty; work != 0; work &= work - 1) {
        int m = ctz32(work);
        CPUTLBDesc *desc = cpu->neg.tlb.d[m];
        size_t groups = tlb_n_entries(&cpu->neg.tlb.f[TLB_F(m)]) >> TLB_GROUP_BITS;

        for (int k = 0; k < 8; k++) {
            size_t n = (first + k) & (groups - 1);

            if (desc->local[n / 64] >> (n % 64) & 1) {
                CPUTLBGroup *g = &desc->group[n];

                for (uint64_t u = g->used & ~g->global; u; u &= u - 1) {
                    if (watch_region(desc->check[(n << TLB_GROUP_BITS) + ctz64(u)].page) == region) {
                        return true;
                    }
                }
            }
            if (desc->fars && desc->fars->count && far_find(desc->fars, first + k)) {
                return true;
            }
        }
    }
    for (int s = 0; s < 2; s++) {
        const CPUTLBCode *k = s ? &cs->session_code : &cs->cur->code;

        for (unsigned i = 0; i < k->n; i++) {
            if (k->check[i].page && watch_region(k->e[i].page) == region) {
                return true;
            }
        }
    }
    return false;
}

/* Leave out the tables that nothing comes from any more. */
static void watch_prune(CPUState *cpu, uint16_t idxmap, CPUTLBWatch *w)
{
    unsigned n = 0, place;

    memset(w->hash, 0, sizeof(w->hash));
    w->n_large = 0;
    for (unsigned i = 0; i < w->n; i++) {
        if (watch_in_use(cpu, idxmap, w->t[i].region)) {
            w->t[n] = w->t[i];
            w->n_large += w->t[n].page == WATCH_NO_PAGE;
            watch_find(w, w->t[n].region, &place);
            w->hash[place] = ++n;
        }
    }
    w->n = n;
    w->upper_again = true;
}

/*
 * Which tables may be different now?  Their entries have to be compared after this.  Not with the lock of the TLB.
 */
static void watch_look(CPUState *cpu, CPUTLBWatch *w)
{
    uint64_t seen = 0;
    bool same = !w->upper_again;

    for (unsigned i = 0; same && i < w->n_upper; i++) {
        same = w->upper[i].noted == watch_id(w->upper[i].page);
    }
    if (!same) {
        /* Walk the way to each table again. */
        typeof(w->upper[0]) was[WATCH_UPPER];
        unsigned n_was = w->n_upper;

        for (unsigned i = 0; i < n_was; i++) {
            was[i].page = w->upper[i].page;
            was[i].noted = watch_try(cpu, was[i].page, &seen);
        }
        smp_rmb();
        w->n_upper = 0;
        w->upper_again = false;
        cpu->neg.tlb.c.watch_walks++;
        for (unsigned i = 0; i < w->n; i++) {
            WatchTable *t = &w->t[i];
            uint32_t way[3], page, rights;
            int levels = x86_watch_way(cpu, watch_address(t->region), way, &page, &rights);

            if (page != t->page || rights != t->rights) {
                w->n_large += (page == WATCH_NO_PAGE) - (t->page == WATCH_NO_PAGE);
                t->page = page;
                t->rights = rights;
                t->noted = WATCH_NONE;
            } else if (page == WATCH_NO_PAGE) {
                t->noted = WATCH_NONE;
            }
            for (int l = 0; l < levels; l++) {
                unsigned k = w->n_upper;

                while (k > 0 && w->upper[k - 1].page != way[l]) {
                    k--;
                }
                if (k) {
                    continue;
                }
                if (w->n_upper == WATCH_UPPER) {
                    w->upper_again = true;
                    break;
                }
                w->upper[w->n_upper].page = way[l];
                w->upper[w->n_upper].noted = WATCH_NONE;
                for (k = 0; k < n_was; k++) {
                    if (was[k].page == way[l]) {
                        w->upper[w->n_upper].noted = was[k].noted;
                    }
                }
                if (k == n_was && w->upper[w->n_upper].noted == WATCH_NONE) {
                    /* A new one: begin to watch it. */
                    watch_try(cpu, way[l], &seen);
                }
                w->n_upper++;
            }
        }
    }

    w->n_changed = 0;
    for (unsigned i = 0; i < w->n; i++) {
        WatchTable *t = &w->t[i];

        if (t->page == WATCH_NO_PAGE) {
            /* It comes from a page of the upper levels, so it is right if none of them has changed. */
            if (t->noted != WATCH_NONE) {
                continue;
            }
            t->maybe = 1;
        } else {
            if (likely(t->noted != WATCH_NONE && t->noted == watch_id(t->page))) {
                continue;
            }
            t->maybe = watch_try(cpu, t->page, &seen);
        }
        w->changed[w->n_changed++] = i;
    }
    smp_rmb();
    cpu->neg.tlb.c.watch_tables += w->n;
    cpu->neg.tlb.c.watch_changed += w->n_changed;
}

/* They have been compared. */
static void watch_done(CPUTLBWatch *w)
{
    for (unsigned i = 0; i < w->n_changed; i++) {
        WatchTable *t = &w->t[w->changed[i]];

        t->noted = t->maybe;
    }
}
'''

open(ROOT + "accel/tcg/watch.c.inc", "w").write(WATCH_C)
print("watch: accel/tcg/watch.c.inc OK")

# ---- a virtual CPU says when it is outside of generated code ----
s = open(ROOT + "accel/tcg/watch.c.inc").read()
for a, b in (("""void tlb_watch_pass(CPUState *cpu)
{
    qatomic_set(&cpu->neg.tlb.c.watch_seen, qatomic_read(&watch_clock));
}
""", """void tlb_watch_pass(CPUState *cpu)
{
    qatomic_set(&watch_cpus[cpu->cpu_index % WATCH_CPUS].seen, qatomic_read(&watch_clock));
}
"""), ("""    qatomic_store_release(&cpu->neg.tlb.c.watch_seen, UINT64_MAX);
""", """    qatomic_store_release(&watch_cpus[cpu->cpu_index % WATCH_CPUS].seen, UINT64_MAX);
"""), ("""            seen = MIN(seen, qatomic_load_acquire(&cpu->neg.tlb.c.watch_seen));
""", """            seen = MIN(seen, qatomic_load_acquire(&watch_cpus[cpu->cpu_index % WATCH_CPUS].seen));
"""), ("""static uint64_t watch_clock QEMU_ALIGNED(64);
""", """static uint64_t watch_clock QEMU_ALIGNED(64);

/* The clock of the watches when a virtual CPU was outside of generated code for the last time */
#define WATCH_CPUS      64
static struct {
    uint64_t seen QEMU_ALIGNED(64);
} watch_cpus[WATCH_CPUS];
"""), ("""        current_cpu ? current_cpu->neg.tlb.c.watch_ends++ : 0;
""", """        if (current_cpu) {
            current_cpu->neg.tlb.c.watch_ends++;
        }
""")):
    if s.count(a) != 1:
        sys.exit("watch.py: watch.c.inc: found %d of:\n%s" % (s.count(a), a))
    s = s.replace(a, b)

s += r'''
/* What has to be compared: see watch_look() */
static void watch_compare_locked(CPUState *cpu, uint16_t idxmap, CPUTLBWatch *w)
{
    cpu->neg.tlb.c.compares++;
    tlb_forget_stack(cpu);
    for (uint16_t work = idxmap & cpu->neg.tlb.c.dirty; work != 0; work &= work - 1) {
        int m = ctz32(work);
        CPUTLBDesc *desc = cpu->neg.tlb.d[m];
        CPUTLBDescFast *fast = &cpu->neg.tlb.f[TLB_F(m)];
        size_t groups = tlb_n_entries(fast) >> TLB_GROUP_BITS;

        desc->vindex = 0;
        for (int i = 0; i < CPU_VTLB_SIZE; i++) {
            flat_drop_both_locked(desc, &desc->vtable[i]);
        }
        memset(desc->vtable, -1, sizeof(desc->vtable));

        for (unsigned c = 0; c < w->n_changed; c++) {
            uint64_t first = (uint64_t)watch_address(w->t[w->changed[c]].region) >> (TARGET_PAGE_BITS + TLB_GROUP_BITS);

            for (int k = 0; k < 8; k++) {
                size_t n = (first + k) & (groups - 1);

                if (desc->local[n / 64] >> (n % 64) & 1) {
                    tlb_recheck_group_locked(cpu, desc, fast, n, false, 0, 1);
                }
                if (desc->fars && desc->fars->count) {
                    unsigned f = far_find(desc->fars, first + k);

                    if (f) {
                        far_recheck_group_locked(cpu, desc, f, 0);
                    }
                }
            }
        }
    }
}

/* As tlb_recheck_list(), but only what comes from a table that has changed. */
static void watch_compare_list(CPUState *cpu, CPUTLBWatch *w, CPUTLBCode *k, bool private, unsigned most)
{
    unsigned changed = 0, place;

    if (k->more) {
        tlb_clear_jmp_cache(cpu, private);
        return;
    }
    for (unsigned a = 0; a < k->ngroups; a++) {
        CPUTLBCodeGroup *g = &k->group[a];
        uint32_t region = g->t.region >> 3 & MAKE_64BIT_MASK(0, 27);
        const WatchTable *t;

        if (!g->t.used) {
            continue;
        }
        t = watch_find(w, region, &place);
        if (!t) {
            /* Code of the kernel that another program has used: find out the table with the next look. */
            t = watch_add(w, region, WATCH_NO_PAGE);
        }
        if (t && t->page != WATCH_NO_PAGE && t->noted != WATCH_NONE &&
            g->noted == t->noted && g->page == t->page && g->rights == t->rights) {
            continue;
        }
        if (tlb_recheck_code_group(cpu, k, g, private, most, &changed)) {
            return;
        }
        g->noted = t && t->page != WATCH_NO_PAGE ? t->noted : WATCH_NONE;
        g->page = t ? t->page : WATCH_NO_PAGE;
        g->rights = t ? t->rights : 0;
    }
    tlb_recheck_alone(cpu, k, private, most, &changed);
}

/*
 * The guest has changed to this address space and expects that it knows nothing about it.  False: compare everything.
 * Afterwards watch_done(), in any case.
 */
static CPUTLBWatch *watch_begin(CPUState *cpu, bool all, bool *part)
{
    CPUTLBWatch *w = tlb_watch_on ? cpu->neg.tlb.c.ctxs->cur->watch : NULL;

    *part = false;
    if (!w) {
        return NULL;
    }
    if (w->off) {
        w->off--;
        return NULL;
    }
    watch_look(cpu, w);
    *part = !all && !w->all && ++w->round % 1024 && w->n_changed <= w->n / 2 + 16;
    return w;
}

static void watch_end(CPUState *cpu, uint16_t idxmap, CPUTLBWatch *w, bool part)
{
    watch_done(w);
    if (!part) {
        cpu->neg.tlb.c.watch_full++;
        if (w->all || !(w->round % 1024)) {
            watch_prune(cpu, idxmap, w);
            w->all = false;
            w->off = w->n > WATCH_TABLES * 3 / 4 ? 1000 : 0;
        }
    }
}
'''
open(ROOT + "accel/tcg/watch.c.inc", "w").write(s)

sub("include/hw/core/cpu.h", [("""    uint64_t kept;              /* entries that had to go, but generated code still finds their page: see far.c.inc */
""", """    uint64_t kept;              /* entries that had to go, but generated code still finds their page: see far.c.inc */
    /* See watch.c.inc: watches that have begun and ended, tables looked at, those with something to compare, ways to all of them, all entries */
    uint64_t watch_begins, watch_ends, watch_tables, watch_changed, watch_walks, watch_full;
    bool walking;               /* mmu_translate() is at work: it "writes" to the page tables, but changes nothing except the marks */
"""), ("""typedef struct CPUWalkCache {
    uint32_t epoch;
""", """typedef struct CPUWalkCache {
    uint32_t epoch;
    uint32_t page[CPU_WALK_ENTRIES];    /* for each of @e: the page of the table, a ram_addr_t >> TARGET_PAGE_BITS */
""")])

sub("include/exec/cputlb.h", [("""/* target/i386/tcg/system/excp_helper.c: compare with the page tables */
""", """/* accel/tcg/watch.c.inc: which page tables have changed? */
extern bool tlb_watch_on;
void tlb_watch_pass(CPUState *cpu);
void tlb_watch_idle(CPUState *cpu);
void tlb_watch_written(ram_addr_t addr);
void tlb_watch_entry(CPUState *cpu, vaddr addr, uint32_t page);
void tlb_watch_unknown(CPUState *cpu);
bool tlb_watch_has(ram_addr_t addr);
int x86_watch_way(CPUState *cs, vaddr addr, uint32_t *way, uint32_t *page, uint32_t *rights);

/* target/i386/tcg/system/excp_helper.c: compare with the page tables */
""")])

# ---- the comparison of one group, of one group of pages with code, and of the others ----
s = open(ROOT + "accel/tcg/cputlb.c").read()


def once(a):
    if s.count(a) != 1:
        sys.exit("watch.py: cputlb.c: found %d of:\n%s" % (s.count(a), a))


HEAD = """/*
 * Compare all entries of the current address space with the page tables.  @all: also those that are the same for all programs.
 * They only change when the system says so.
 */
static void tlb_recheck_locked(CPUState *cpu, uint16_t idxmap, bool all)
{
"""
FIRST = """                unsigned b = ctz64(used);
                size_t first = (size_t)(i * 64 + b) << TLB_GROUP_BITS;
                CPUTLBGroup *g = &desc->group[i * 64 + b];
"""
LAST = """                        tlb_set_group(desc, first + ctz64(left), k->page, k->pte, x86_check_is_plain(k->page, k->pte), false);
                    }
                }
"""
once(HEAD)
once(FIRST)
once(LAST)
a = s.index(FIRST)
b = s.index(LAST) + len(LAST)
body = s[a:b]
s = s[:a] + "                tlb_recheck_group_locked(cpu, desc, fast, i * 64 + ctz64(used), all, turn, round);\n" + s[b:]
body = "".join(l[12:] if l.startswith(" " * 12) else l for l in body[len(FIRST):].splitlines(True))
s = s.replace(HEAD, """/* The group @n of a table: see tlb_recheck_locked() */
static void tlb_recheck_group_locked(CPUState *cpu, CPUTLBDesc *desc, CPUTLBDescFast *fast, size_t n_group, bool all,
                                     uint64_t turn, unsigned round)
{
    unsigned i = n_group / 64, b = n_group % 64;
    size_t first = n_group << TLB_GROUP_BITS;
    CPUTLBGroup *g = &desc->group[n_group];
""" + body + """}

""" + HEAD)

A = """        if (!g->t.used) {
            continue;
        }
        if (!x86_recheck_group(cpu, &g->t, &differ)) {
            differ = g->t.used;
        }
"""
B = """            g->t.used &= ~(1ull << b);
            tlb_code_changed(cpu, k, i, private);
        }
    }
"""
C = """    for (unsigned first = 0; first < k->n; first += 64) {
        uint64_t which = k->alone[first / 64], any, differ;
"""
D = """        for (which = k->full ? 0 : k->alone[first / 64]; which; which &= which - 1) {
            tlb_code_join(k, first + ctz64(which));
        }
    }
}
"""
E = """/* The same for the pages with code. */
static void tlb_recheck_list(CPUState *cpu, CPUTLBCode *k, bool private, unsigned most)
{
"""
for x in (A, B, C, D, E):
    once(x)
group = s[s.index(A) + len("        if (!g->t.used) {\n            continue;\n        }\n"):s.index(B) + len(B) - len("    }\n")]
alone = s[s.index(C):s.index(D) + len(D)]
if group.count("return;") != 1 or alone.count("return;") != 1 or group.count("++changed") != 1 or alone.count("++changed") != 1:
    sys.exit("watch.py: the comparison of pages with code looks different")
group = "".join(l[4:] if l.startswith("    ") else l for l in group.splitlines(True))
start = s.index(E)
s = s[:start] + """/* A group of pages with code.  True: too much has changed, and everything has been forgotten. */
static bool tlb_recheck_code_group(CPUState *cpu, CPUTLBCode *k, CPUTLBCodeGroup *g, bool private, unsigned most, unsigned *changed)
{
    uint64_t differ;

""" + group.replace("++changed", "++*changed").replace("return;", "return true;") + """    return false;
}

/* The pages with code that are in no group */
static void tlb_recheck_alone(CPUState *cpu, CPUTLBCode *k, bool private, unsigned most, unsigned *changed)
{
""" + alone.replace("++changed", "++*changed") + """
""" + E + """    unsigned changed = 0;

    /* The caller has forgotten the return addresses. */
    if (k->more) {
        tlb_clear_jmp_cache(cpu, private);
        return;
    }
    for (unsigned a = 0; a < k->ngroups; a++) {
        if (k->group[a].t.used && tlb_recheck_code_group(cpu, k, &k->group[a], private, most, &changed)) {
            return;
        }
    }
    tlb_recheck_alone(cpu, k, private, most, &changed);
}
""" + s[s.index(D) + len(D):]
open(ROOT + "accel/tcg/cputlb.c", "w").write(s)
print("watch: the comparisons OK")

sub("accel/tcg/cputlb.c", [("""#include "far.c.inc"
""", """#include "far.c.inc"
static void watch_first(void);
"""), ("""typedef struct CPUTLBCodeGroup {
    CPUTLBGroup t;
""", """typedef struct CPUTLBCodeGroup {
    CPUTLBGroup t;
    /* See watch.c.inc: right for this watch of this table */
    uint64_t noted;
    uint32_t page, rights;
"""), ("""    if (!g->t.used) {
        g->t.region = region;
""", """    if (!g->t.used) {
        g->noted = UINT64_MAX;
        g->t.region = region;
"""), ("""    uint16_t round;             /* see tlb_recheck_locked() */
""", """    uint16_t round;             /* see tlb_recheck_locked() */
    struct CPUTLBWatch *watch;  /* the page tables that are in use here: see watch.c.inc */
"""), ("""    tlb_flat_init();
    far_init();
""", """    tlb_flat_init();
    far_init();
    watch_first();
"""), ("""/* @others: 0: only the current address space, 1: all that have it as a page that is the same for all, 2: all */
""", """/* @others: 0: only the current address space, 1: all that have it as a page that is the same for all, 2: all of them */
"""), ("""void tlb_unprotect_code(ram_addr_t ram_addr)
{
""", """void tlb_unprotect_code(ram_addr_t ram_addr)
{
    if (tlb_watch_on) {
        watch_unprotect(ram_addr);
        return;
    }
"""), ("""    if (!cpu_physical_memory_get_dirty_flag(ram_addr, DIRTY_MEMORY_CODE)) {
        CPUTLBCommon *c = &cpu->neg.tlb.c;
""", """    if (!cpu_physical_memory_get_dirty_flag(ram_addr, DIRTY_MEMORY_CODE) &&
        !(cpu->neg.tlb.c.walking && tlb_watch_has(ram_addr))) {
        CPUTLBCommon *c = &cpu->neg.tlb.c;

        if (tlb_watch_on) {
            tlb_watch_written(ram_addr);
        }
"""), ("""static bool tlb_switch_to(CPUState *cpu, uint32_t tag, bool keep, uint64_t from, uint64_t root, uint16_t idxmap);
""", """static bool tlb_switch_to(CPUState *cpu, uint32_t tag, bool keep, uint64_t from, uint64_t root, uint16_t idxmap);

static void tlb_protect_code_page(ram_addr_t ram_addr);
#include "watch.c.inc"
"""), ("""    CPUTLBCommon *c = &cpu->neg.tlb.c;

    if (unlikely(!(++c->switches % 16))) {
""", """    CPUTLBCommon *c = &cpu->neg.tlb.c;

    if (tlb_watch_on) {
        tlb_watch_pass(cpu);
    }
    if (unlikely(!(++c->switches % 16))) {
"""), ("""    bool empty = false, fresh, all = false, missed = false;
""", """    bool empty = false, fresh, all = false, missed = false, part = false;
    CPUTLBWatch *w = NULL;
"""), ("""    if (empty) {
        if (fresh) {
""", """    if (empty) {
        watch_reset(cs->cur->watch);
        if (fresh) {
"""), ("""    } else if (!keep) {
        qemu_spin_lock(&c->lock);
        tlb_recheck_locked(cpu, idxmap, all);
        qemu_spin_unlock(&c->lock);
""", """    } else if (!keep) {
        w = watch_begin(cpu, all, &part);
        if (!part || w->n_changed) {
            qemu_spin_lock(&c->lock);
            if (part) {
                watch_compare_locked(cpu, idxmap, w);
            } else {
                tlb_recheck_locked(cpu, idxmap, all);
            }
            qemu_spin_unlock(&c->lock);
        }
        if (w) {
            watch_end(cpu, idxmap, w, part);
        }
"""), ("""        if (next == cur) {
            tb_ras_clear(cpu);
        }
        tlb_recheck_code(cpu, true);
    }
""", """        if (next == cur) {
            tb_ras_clear(cpu);
        }
        if (w) {
            watch_compare_list(cpu, w, &cs->cur->code, true, 64);
        } else {
            tlb_recheck_list(cpu, &cs->cur->code, true, 64);
        }
    }
"""), ("""        if (next == cur) {
            tb_ras_clear(cpu);
        }
        tlb_recheck_list(cpu, &cs->session_code, false, 512);
""", """        if (next == cur) {
            tb_ras_clear(cpu);
        }
        if (w) {
            watch_compare_list(cpu, w, &cs->session_code, false, 512);
        } else {
            tlb_recheck_list(cpu, &cs->session_code, false, 512);
        }
""")])

s = open(ROOT + "accel/tcg/watch.c.inc").read()
if s.count("    tlb_protect_code((ram_addr_t)page << TARGET_PAGE_BITS);\n") != 1:
    sys.exit("watch.py: tlb_protect_code")
s = s.replace("    /* There may be entries already. */", "    /* There may be entries already. */")
s += r'''
/* Is this page watched?  Then there is no code from it. */
bool tlb_watch_has(ram_addr_t addr)
{
    return tlb_watch_on && watch_id(addr >> TARGET_PAGE_BITS) != 0;
}
'''
open(ROOT + "accel/tcg/watch.c.inc", "w").write(s)

s = open(ROOT + "accel/tcg/cputlb.c").read()
s = s.replace("static void tlb_protect_code_page(ram_addr_t ram_addr);\n", "")
open(ROOT + "accel/tcg/cputlb.c", "w").write(s)

# ---- who writes to the memory ----
sub("accel/tcg/tb-maint.c", [("""    p = page_find(start >> TARGET_PAGE_BITS);
    if (!p) {
        return;
    }
""", """    p = page_find(start >> TARGET_PAGE_BITS);
    if (!p) {
        if (tlb_watch_on) {
            /* It was only watched: see watch.c.inc. */
            tlb_unprotect_code(start & TARGET_PAGE_MASK);
        }
        return;
    }
"""), ("""        PageDesc *pd = page_find(index);
        tb_page_addr_t page_start, page_last;

        if (pd == NULL) {
""", """        PageDesc *pd = page_find(index);
        tb_page_addr_t page_start, page_last;

        if (tlb_watch_on) {
            tlb_watch_written((ram_addr_t)index << TARGET_PAGE_BITS);
        }
        if (pd == NULL) {
""")])

sub("accel/tcg/cpu-exec.c", [("""#include "qemu/osdep.h"
""", """#include "qemu/osdep.h"
#ifndef CONFIG_USER_ONLY
#include "exec/cputlb.h"
#endif
"""), ("""        while (!cpu_handle_interrupt(cpu, &last_tb)) {
            TranslationBlock *tb;
            vaddr pc;
            uint64_t cs_base;
            uint32_t flags, cflags;

""", """        while (!cpu_handle_interrupt(cpu, &last_tb)) {
            TranslationBlock *tb;
            vaddr pc;
            uint64_t cs_base;
            uint32_t flags, cflags;

#ifndef CONFIG_USER_ONLY
            if (tlb_watch_on) {
                tlb_watch_pass(cpu);
            }
#endif
""")])

sub("accel/tcg/tcg-accel-ops-mttcg.c", [("""#include "qemu/osdep.h"
""", """#include "qemu/osdep.h"
#include "exec/cputlb.h"
"""), ("""        qatomic_set_mb(&cpu->exit_request, 0);
        qemu_wait_io_event(cpu);
""", """        qatomic_set_mb(&cpu->exit_request, 0);
        if (tlb_watch_on) {
            tlb_watch_idle(cpu);
        }
        qemu_wait_io_event(cpu);
        if (tlb_watch_on) {
            tlb_watch_pass(cpu);
            smp_mb();
        }
""")])

# ---- x86: the walk, and the marks "accessed" and "dirty" without a write that ends the watch ----
sub("target/i386/tcg/system/excp_helper.c", [("""#include "qemu/osdep.h"
""", """#include "qemu/osdep.h"
#include "exec/ram_addr.h"
"""), ("""        if (now != k[j].pte ||
""", """        /* An entry that is not known has 0, as an empty one in the page tables: with NX in the level above, that was "the same". */
        if (now != k[j].pte || !(now & PG_PRESENT_MASK) ||
"""), ("""    e->tag = tag;
    e->ctx = ctx;
    e->table = table;
    e->prot = perm;
""", """    e->tag = tag;
    e->ctx = ctx;
    e->table = table;
    e->prot = perm;
    w->page[e - w->e] = ram_addr >> TARGET_PAGE_BITS;
"""), ("""void tlb_fetch_entry(CPUState *cpu, int mmu_idx, vaddr addr);    /* accel/tcg/cputlb.c */
""", """/*
 * The pages of the upper levels that decide about @addr, and the one with the last level.  @page: UINT32_MAX if the way ends before,
 * at a large page or an empty entry.  Returns the number of pages in @way.
 */
int x86_watch_way(CPUState *cs, vaddr addr, uint32_t *way, uint32_t *page, uint32_t *rights)
{
    CPUX86State *env = cpu_env(cs);
    uint64_t pte, perm = PG_NX_MASK | PG_USER_MASK | PG_RW_MASK;
    const uint64_t *table;
    ram_addr_t ram_addr;
    int n = 0;

    *page = UINT32_MAX;
    *rights = 0;
    table = tlb_plain_ram(cs, env->cr[3] & PG_ADDRESS_MASK, &ram_addr);
    for (int shift = 39; table; shift -= 9) {
        if (shift == 12) {
            *page = ram_addr >> TARGET_PAGE_BITS;
            *rights = x86_check_bits(perm, 12);
            break;
        }
        way[n++] = ram_addr >> TARGET_PAGE_BITS;
        pte = qatomic_read(&table[(addr >> shift) & 0x1ff]);
        if (!(pte & PG_PRESENT_MASK) || (pte & PG_PSE_MASK)) {
            break;
        }
        perm &= pte ^ PG_NX_MASK;
        table = tlb_plain_ram(cs, pte & PG_ADDRESS_MASK, &ram_addr);
    }
    return n;
}

/* The page with the last level of the page tables for @addr, for which x86_fast_walk() has just been called */
static inline uint32_t x86_walk_page(CPUState *cs, vaddr addr)
{
    uint64_t tag = addr >> 21;

    return cs->neg.tlb.c.walk->page[(tag ^ (tag >> 18)) % CPU_WALK_ENTRIES];
}

/* Set the marks @need in an entry of the last level, as the CPU does it.  False: let mmu_translate() do it. */
static bool x86_fast_mark(CPUState *cs, vaddr addr, uint64_t pte, uint64_t need)
{
    uint64_t tag = addr >> 21;
    CPUWalkCache *w = cs->neg.tlb.c.walk;
    unsigned i = (tag ^ (tag >> 18)) % CPU_WALK_ENTRIES;
    ram_addr_t ram_addr = (ram_addr_t)w->page[i] << TARGET_PAGE_BITS | (addr >> 12 & 0x1ff) << 3;

    if (!cpu_physical_memory_get_dirty_flag(ram_addr, DIRTY_MEMORY_CODE) && !tlb_watch_has(ram_addr)) {
        return false;           /* there may be code in it */
    }
    if (qatomic_cmpxchg(&w->e[i].table[addr >> 12 & 0x1ff], pte, pte | need) != pte) {
        return false;
    }
    if (cpu_physical_memory_range_includes_clean(ram_addr, 8, DIRTY_CLIENTS_NOCODE)) {
        cpu_physical_memory_set_dirty_range(ram_addr, 8, DIRTY_CLIENTS_NOCODE);
    }
    return true;
}

void tlb_fetch_entry(CPUState *cpu, int mmu_idx, vaddr addr);    /* accel/tcg/cputlb.c */
"""), ("""    if ((pte & need) != need) {
        return false;
    }
    prot = x86_fast_prot(env, mmu_idx, pte, perm);
    if (!(prot & (1 << access_type))) {
        return false;
    }
""", """    if ((pte & need) != need && (!tlb_watch_on || shift != 12)) {
        return false;
    }
    prot = x86_fast_prot(env, mmu_idx, pte | need, perm);
    if (!(prot & (1 << access_type))) {
        return false;
    }
    if ((pte & need) != need) {
        if (!x86_fast_mark(cs, addr, pte, need)) {
            return false;
        }
        pte |= need;
    }
"""), ("""    tlb_set_page_ram(cs, mmu_idx, addr, &full, host, ram_addr);
    return true;
}
""", """    if (tlb_watch_on && full.scope != TLB_SCOPE_GLOBAL) {
        tlb_watch_entry(cs, addr, shift == 12 ? x86_walk_page(cs, addr) : UINT32_MAX);
    }
    tlb_set_page_ram(cs, mmu_idx, addr, &full, host, ram_addr);
    return true;
}
"""), ("""    if (get_physical_address(env, addr, access_type, mmu_idx, &out, &err,
                             retaddr)) {
""", """    /* It needs the addresses of the tables, and comes here for them, too. */
    bool found, walking = cs->neg.tlb.c.walking;

    cs->neg.tlb.c.walking = true;
    found = get_physical_address(env, addr, access_type, mmu_idx, &out, &err, retaddr);
    cs->neg.tlb.c.walking = walking;
    if (found) {
"""), ("""            1 << shift == out.page_size &&
""", """            1 << shift == out.page_size &&
            /* Another CPU may have changed it since then: an entry with the old rights must not be noted with the new ones. */
            x86_fast_prot(env, mmu_idx, pte, perm) == (out.prot & (PAGE_READ | PAGE_WRITE | PAGE_EXEC)) &&
            ((pte & PG_GLOBAL_MASK) && (env->cr[4] & CR4_PGE_MASK)) == (out.scope == TLB_SCOPE_GLOBAL) &&
"""), ("""            full.extra.x86.plain = x86_check_plain(pte, perm, shift);
        }
        tlb_set_page_full(cs, mmu_idx, addr & TARGET_PAGE_MASK, &full);
""", """            full.extra.x86.plain = x86_check_plain(pte, perm, shift);
            if (tlb_watch_on && full.scope != TLB_SCOPE_GLOBAL) {
                tlb_watch_entry(cs, is_mmu_index_32(mmu_idx) ? (uint32_t)addr : addr,
                                shift == 12 ? x86_walk_page(cs, is_mmu_index_32(mmu_idx) ? (uint32_t)addr : addr) : UINT32_MAX);
            }
        } else if (tlb_watch_on && full.scope != TLB_SCOPE_GLOBAL && full.scope != TLB_SCOPE_PHYS) {
            tlb_watch_unknown(cs);
        }
        tlb_set_page_full(cs, mmu_idx, addr & TARGET_PAGE_MASK, &full);
"""), ("""    static uint64_t last[18];
    static int64_t then;
    uint64_t n[18] = { 0 }, d[18];
""", """    static uint64_t last[24];
    static int64_t then;
    uint64_t n[24] = { 0 }, d[24];
"""), ("""        n[17] += c->kept;
""", """        n[17] += c->kept;
        n[18] += c->watch_begins;
        n[19] += c->watch_ends;
        n[20] += c->watch_tables;
        n[21] += c->watch_changed;
        n[22] += c->watch_walks;
        n[23] += c->watch_full;
""")])

s = open(ROOT + "target/i386/tcg/system/excp_helper.c").read()
i = s.index('fprintf(stderr, "addresses: ')
j = s.index(");\n", i) + 3
s = s[:j] + """        if (tlb_watch_on && d[4]) {
            fprintf(stderr, "page tables: %.1f looked at with each change, %.1f of them compared, %.0f times/s the way to all, %.0f times/s everything; "
                    "%.0f watches/s, %.0f of them ended/s\\n",
                    (double)d[20] / d[4], (double)d[21] / d[4], d[22] / sec, d[23] / sec, d[18] / sec, d[19] / sec);
        }
""" + s[j:]
open(ROOT + "target/i386/tcg/system/excp_helper.c", "w").write(s)
print("watch: the log OK")
