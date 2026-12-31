#!/usr/bin/env python3
"""lists.py <qemu-src> (after shadow.py): pages with code are compared 64 at a time.

At a switch to another program the pages with code are compared with the page tables, too: those of the program, and since session.py
those of the kernel of Windows that belong to a session.  That was done one by one, 200 to 1000 times at each switch, and took longer
than all the rest of a switch.

Addresses of data are compared in groups: 256 KB of addresses have their 64 entries in the page tables next to each other.  Pages with
code are now put into such groups, too, after they have been compared once.  Those that do not fit stay alone.
The return addresses are forgotten once at a switch, not up to three times.
Groups were only possible where the upper levels of the page tables allow everything, as in programs.  In the kernel of Windows they do
not allow the use by programs.  So a group remembers which rights its pages have, and the upper levels only have to allow these.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("lists.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("lists: %s OK" % path)


sub("include/hw/core/cpu.h", [("""    uint64_t region;            /* the 256 KB the others are for; -1: not all for the same, or not plain */
""", """    uint64_t region;            /* the 256 KB the others are for; -1: not all for the same, or not plain */
    uint64_t rights;            /* and all rights that any of these has: the lower bits of CPUTLBCheck.page */
"""), ("""#define TLB_CHECK_USED  1
""", """#define TLB_CHECK_USED  1
#define TLB_CHECK_RIGHTS 0xe
""")])

sub("target/i386/tcg/system/excp_helper.c", [("""    const uint64_t all = PG_NX_MASK | PG_USER_MASK | PG_RW_MASK;
    const uint64_t *table;
    uint64_t perm, pte, d = 0;
    int shift;

    if (g->region == -1 || !x86_fast_table(cs, cpu_env(cs), g->region << 18, &table, &perm, &pte, &shift) ||
        shift != 12 || (perm & all) != all) {
        return false;
    }
""", """    const uint64_t *table;
    uint64_t perm, pte, d = 0, used = g->used & ~g->global;
    int shift;

    /* The last level decides about the rights, if those above do not take away any of them. */
    if (g->region == -1 || !x86_fast_table(cs, cpu_env(cs), g->region << 18, &table, &perm, &pte, &shift) ||
        shift != 12 || (g->rights & ~x86_check_bits(perm, 12))) {
        return false;
    }
"""), ("""    for (int j = 0; j < 64; j += 4) {
        __m256i same = _mm256_cmpeq_epi64(_mm256_loadu_si256((const __m256i *)&table[j]),
                                          _mm256_loadu_si256((const __m256i *)&g->pte[j]));

        d |= (uint64_t)(uint32_t)_mm256_movemask_pd(_mm256_castsi256_pd(same)) << j;
    }
    *differ = g->used & ~g->global & ~d;
#else
    for (uint64_t u = g->used & ~g->global; u; u &= u - 1) {
""", """    for (uint64_t u = used; u; ) {
        int j = ctz64(u) & ~7;
        __m256i a = _mm256_cmpeq_epi64(_mm256_loadu_si256((const __m256i *)&table[j]),
                                       _mm256_loadu_si256((const __m256i *)&g->pte[j]));
        __m256i b = _mm256_cmpeq_epi64(_mm256_loadu_si256((const __m256i *)&table[j + 4]),
                                       _mm256_loadu_si256((const __m256i *)&g->pte[j + 4]));

        d |= (uint64_t)(uint32_t)(_mm256_movemask_pd(_mm256_castsi256_pd(a)) |
                                  _mm256_movemask_pd(_mm256_castsi256_pd(b)) << 4) << j;
        u &= ~(0xffull << j);
    }
    *differ = used & ~d;
#else
    for (uint64_t u = used; u; u &= u - 1) {
""")])

sub("accel/tcg/cputlb.c", [("""typedef struct CPUTLBCode {
    unsigned n, size;           /* @size is a power of two, or 0 before the first one */
""", """/* Pages with code whose entries in the page tables are neighbours */
#define TLB_CODE_GROUPS 64
typedef struct CPUTLBCodeGroup {
    CPUTLBGroup t;
    uint16_t at[64];            /* index in CPUTLBCode.e[] */
} CPUTLBCodeGroup;

typedef struct CPUTLBCode {
    unsigned n, size;           /* @size is a power of two, or 0 before the first one */
    unsigned ngroups;
    bool full;                  /* there is no place for another group */
    CPUTLBCodeGroup *group;     /* NULL before the first one */
    uint64_t alone[TLB_CODE_PAGES_MAX / 64];    /* those that are not in a group: compared one by one */
"""), ("""static inline void tlb_set_group(CPUTLBDesc *desc, size_t index, uint64_t page, uint64_t pte, bool plain, bool global)
{
""", """/* @page: with the bits of CPUTLBCheck */
static inline void tlb_set_group(CPUTLBDesc *desc, size_t index, uint64_t page, uint64_t pte, bool plain, bool global)
{
"""), ("""    if (!(g->used & ~g->global & ~bit)) {
        g->region = region;
    } else if (g->region != region) {
        g->region = -1;
    }
""", """    if (!(g->used & ~g->global & ~bit)) {
        g->region = region;
        g->rights = 0;
    } else if (g->region != region) {
        g->region = -1;
    }
    g->rights |= page & TLB_CHECK_RIGHTS;
"""), ("""    tlb_set_group(desc, index, page, full->extra.x86.pte, full->extra.x86.plain, full->scope == TLB_SCOPE_GLOBAL);
""", """    tlb_set_group(desc, index, page | full->extra.x86.bits, full->extra.x86.pte, full->extra.x86.plain, full->scope == TLB_SCOPE_GLOBAL);
"""), ("""static void tlb_code_reset(CPUTLBCode *k)
{
""", """static void tlb_code_reset(CPUTLBCode *k)
{
    memset(k->alone, 0, DIV_ROUND_UP(k->n, 64) * sizeof(k->alone[0]));
    k->ngroups = 0;
    k->full = false;
"""), ("""/* All places are in use: leave out those which are not needed any more, or make a larger table. */
""", """static inline void tlb_code_set_alone(CPUTLBCode *k, unsigned i)
{
    k->alone[i / 64] |= 1ull << (i % 64);
}

/* Entry @i will be a different one: take it out of its group. */
static void tlb_code_leave(CPUTLBCode *k, unsigned i)
{
    vaddr page = k->e[i].page;
    unsigned b = (page >> TARGET_PAGE_BITS) % 64;

    for (unsigned a = 0; a < k->ngroups; a++) {
        CPUTLBCodeGroup *g = &k->group[a];

        if (g->t.region == page >> (TARGET_PAGE_BITS + 6) && (g->t.used >> b & 1) && g->at[b] == i) {
            g->t.used &= ~(1ull << b);
        }
    }
}

/* Entry @i has just been compared: from now on together with its neighbours, if that is possible. */
static void tlb_code_join(CPUTLBCode *k, unsigned i)
{
    const CPUTLBCheck *c = &k->check[i];
    uint64_t region = k->e[i].page >> (TARGET_PAGE_BITS + 6);
    unsigned b = (k->e[i].page >> TARGET_PAGE_BITS) % 64;
    CPUTLBCodeGroup *g = NULL;

    if (!x86_check_is_plain(c->page, c->pte)) {
        return;
    }
    for (unsigned a = 0; a < k->ngroups; a++) {
        if (!k->group[a].t.used) {
            g = g ? g : &k->group[a];
        } else if (k->group[a].t.region == region) {
            g = &k->group[a];
            break;
        }
    }
    if (!g) {
        if (!k->group) {
            k->group = g_try_new(CPUTLBCodeGroup, TLB_CODE_GROUPS);
        }
        if (!k->group || k->ngroups == TLB_CODE_GROUPS) {
            k->full = true;
            return;
        }
        g = &k->group[k->ngroups++];
        g->t.used = 0;
    }
    if (!g->t.used) {
        g->t.region = region;
        g->t.global = 0;
        g->t.rights = 0;
    }
    g->t.used |= 1ull << b;
    g->t.pte[b] = c->pte;
    g->t.rights |= c->page & TLB_CHECK_RIGHTS;
    g->at[b] = i;
    k->alone[i / 64] &= ~(1ull << (i % 64));
}

/* All places are in use: leave out those which are not needed any more, or make a larger table. */
"""), ("""    k->n = 0;
    for (unsigned i = 0; i < old.n; i++) {
        if (old.check[i].page) {
""", """    k->n = 0;
    /* They have new numbers. */
    memset(k->alone, 0, sizeof(k->alone));
    k->ngroups = 0;
    k->full = false;
    for (unsigned i = 0; i < old.n; i++) {
        if (old.check[i].page) {
            tlb_code_set_alone(k, k->n);
"""), ("""        if (k->e[i].phys != phys || !k->check[i].page) {
            k->e[i].phys = phys;
""", """        if (k->e[i].phys != phys || !k->check[i].page) {
            tlb_code_leave(k, i);
            tlb_code_set_alone(k, i);
            k->e[i].phys = phys;
"""), ("""    k->check[i].page = page | TLB_CHECK_USED;
    k->check[i].pte = 0;
    k->last = page;
}
""", """    k->check[i].page = page | TLB_CHECK_USED;
    k->check[i].pte = 0;
    tlb_code_set_alone(k, i);
    k->last = page;
}
"""), ("""/* The same for the pages with code. */
static void tlb_recheck_list(CPUState *cpu, CPUTLBCode *k, bool private, unsigned most)
{
    unsigned changed = 0;
""", """/* Entry @i of the list is something else now. */
static void tlb_code_changed(CPUState *cpu, CPUTLBCode *k, unsigned i, bool private)
{
    k->check[i].page = 0;
    k->last = -1;
    for (uint32_t m = private ? tb_jc_private_slots : ~tb_jc_private_slots; m; m &= m - 1) {
        CPUJumpCache *jc = cpu->tb_jmp_cache[ctz32(m)];

        if (jc != tb_jc_none) {
            tb_jc_clear_page(jc, k->e[i].page);
        }
    }
}

/* The same for the pages with code. */
static void tlb_recheck_list(CPUState *cpu, CPUTLBCode *k, bool private, unsigned most)
{
    unsigned changed = 0;
"""), ("""    for (unsigned first = 0; first < k->n; first += 64) {
        uint64_t any, differ = x86_recheck_64(cpu, &k->check[first], -1, &any);

        for (; differ; differ &= differ - 1) {
            unsigned i = first + ctz64(differ);

            if (x86_recheck_code(cpu, k->e[i].page, k->e[i].phys, &k->check[i])) {
                continue;
            }
            if (++changed > most) {
                tlb_clear_jmp_cache(cpu, private);
                return;
            }
            k->check[i].page = 0;
            k->last = -1;
            for (uint32_t m = private ? tb_jc_private_slots : ~tb_jc_private_slots; m; m &= m - 1) {
                CPUJumpCache *jc = cpu->tb_jmp_cache[ctz32(m)];

                if (jc != tb_jc_none) {
                    tb_jc_clear_page(jc, k->e[i].page);
                }
            }
        }
    }
}
""", """    for (unsigned a = 0; a < k->ngroups; a++) {
        CPUTLBCodeGroup *g = &k->group[a];
        uint64_t differ;

        if (!g->t.used) {
            continue;
        }
        if (!x86_recheck_group(cpu, &g->t, &differ)) {
            differ = g->t.used;
        }
        for (; differ; differ &= differ - 1) {
            unsigned b = ctz64(differ), i = g->at[b];

            if (x86_recheck_code(cpu, k->e[i].page, k->e[i].phys, &k->check[i])) {
                if (x86_check_is_plain(k->check[i].page, k->check[i].pte)) {
                    g->t.pte[b] = k->check[i].pte;
                    g->t.rights |= k->check[i].page & TLB_CHECK_RIGHTS;
                } else {
                    g->t.used &= ~(1ull << b);
                    tlb_code_set_alone(k, i);
                }
                continue;
            }
            if (++changed > most) {
                tlb_clear_jmp_cache(cpu, private);
                return;
            }
            g->t.used &= ~(1ull << b);
            tlb_code_changed(cpu, k, i, private);
        }
    }
    for (unsigned first = 0; first < k->n; first += 64) {
        uint64_t which = k->alone[first / 64], any, differ;

        if (!which) {
            continue;
        }
        differ = x86_recheck_64(cpu, &k->check[first], which, &any);
        k->alone[first / 64] = any;
        for (; differ; differ &= differ - 1) {
            unsigned i = first + ctz64(differ);

            if (x86_recheck_code(cpu, k->e[i].page, k->e[i].phys, &k->check[i])) {
                continue;
            }
            if (++changed > most) {
                tlb_clear_jmp_cache(cpu, private);
                return;
            }
            k->alone[first / 64] &= ~(1ull << (i % 64));
            tlb_code_changed(cpu, k, i, private);
        }
        for (which = k->full ? 0 : k->alone[first / 64]; which; which &= which - 1) {
            tlb_code_join(k, first + ctz64(which));
        }
    }
}
""")])

sub("accel/tcg/cputlb.c", [("""    unsigned changed = 0;

    tb_ras_clear(cpu);
    if (k->more) {
""", """    unsigned changed = 0;

    /* The caller has forgotten the return addresses. */
    if (k->more) {
"""), ("""        tlb_recheck_locked(cpu, idxmap, all);
        qemu_spin_unlock(&c->lock);
        tlb_recheck_code(cpu, true);
    }
    if (cs->session_code.n || cs->session_code.more) {
        tlb_recheck_list(cpu, &cs->session_code, false, 512);
    }
""", """        tlb_recheck_locked(cpu, idxmap, all);
        qemu_spin_unlock(&c->lock);
        if (next == cur) {
            tb_ras_clear(cpu);
        }
        tlb_recheck_code(cpu, true);
    }
    if (cs->session_code.n || cs->session_code.more) {
        if (next == cur) {
            tb_ras_clear(cpu);
        }
        tlb_recheck_list(cpu, &cs->session_code, false, 512);
    }
"""), ("""    qemu_spin_unlock(&c->lock);
    tlb_recheck_code(cpu, true);
    if (cs->nonglobal_code) {
""", """    qemu_spin_unlock(&c->lock);
    tb_ras_clear(cpu);
    tlb_recheck_code(cpu, true);
    if (cs->nonglobal_code) {
""")])
