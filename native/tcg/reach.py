#!/usr/bin/env python3
"""reach.py <qemu-src> (after writers.py): the addresses of a program that uses much memory are not looked up again and again.

The table behind the generated code had 16384 entries for each address space, enough for 64 MB.  A game of 2006 walks
through hundreds of MB for each picture: two of three accesses to another page threw away an entry that was needed soon
after, and an access like that takes 150 to 350 ns in place of 30.  The table grows to 131072 entries now, if a program
needs it (14 MB; only then, and only if there is memory): if it loses half as many entries as it has within a second, or
0.2 s when memory is short.  (With 0.2 s for all, Skyrim stayed at 16384 entries and lost 32000 per second on each CPU.)

Linux says often that addresses of a program have changed; then all entries are compared with the page tables (keep.py),
and each time a sixteenth of them was thrown away to get rid of old ones.  That is done much less often now, and to make up for
it the comparison is about eight times as fast: 64 entries at once, if they are neighbours, and they nearly always are.

The list of places that may write to a page (tlb_writers) has room for the larger numbers: 18 bits in place of 16.
"""
import os, sys

ROOT = sys.argv[1].rstrip("/") + "/"
BITS = int(os.environ.get("REACHBITS", "17"))


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new, *want in pairs:
        n = s.count(old)
        if n != (want[0] if want else 1):
            sys.exit("reach.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("reach: %s OK" % path)


sub("accel/tcg/tb-internal.h", [
("""    MIN_CONST(14, TARGET_VIRT_ADDR_SPACE_BITS - TARGET_PAGE_BITS)
""", """    MIN_CONST(%d, TARGET_VIRT_ADDR_SPACE_BITS - TARGET_PAGE_BITS)
""" % BITS),
("""    MIN(14, TARGET_VIRT_ADDR_SPACE_BITS - TARGET_PAGE_BITS)
""", """    MIN(%d, TARGET_VIRT_ADDR_SPACE_BITS - TARGET_PAGE_BITS)
""" % BITS),
])
sub("include/hw/core/cpu.h", [("""#define TLB_MAX_GROUPS      256
""", """#define TLB_MAX_GROUPS      %d
""" % max(256, (1 << BITS) >> 6))])
sub("include/hw/core/cpu.h", [("""            uint64_t pte;
            uint32_t bits;
        } x86;
""", """            uint64_t pte;
            uint32_t bits;
            bool plain;         /* the upper levels allow everything, and it is a page of 4 KB */
        } x86;
"""), ("""#define TLB_CHECK_USED  1
""", """#define TLB_CHECK_USED  1

/* The same for 64 entries that are neighbours in the table: see x86_recheck_group() */
typedef struct CPUTLBGroup {
    uint64_t pte[64];
    uint64_t used;              /* one bit for each entry */
    uint64_t region;            /* the 256 KB they are for; -1: not all for the same, or not plain */
} CPUTLBGroup;
"""), ("""    /* Entries pushed out since the table was last enlarged. */
    size_t n_evicted;
""", """    /* Entries pushed out since this time: see tlb_install() */
    size_t n_evicted;
    int64_t evicted_since;
"""), ("""    CPUTLBCheck *check;
    /* One bit for the host pages""", """    CPUTLBCheck *check;
    CPUTLBGroup *group;         /* behind @check */
    /* One bit for the host pages"""), ("""    size_t elide_flush_count;
} CPUTLBCommon;
""", """    size_t elide_flush_count;
    /* For the log: addresses looked up, entries pushed out by others, comparisons with the page tables, entries compared */
    uint64_t looked, pushed, compares, compared;
} CPUTLBCommon;
""")])
s = open(ROOT + "accel/tcg/cputlb.c").read()
if "system/uwp-memory.h" not in s:
    s = s.replace('#include "qemu/osdep.h"\n', '#include "qemu/osdep.h"\n#include "system/uwp-memory.h"\n', 1)
    open(ROOT + "accel/tcg/cputlb.c", "w").write(s)
sub("accel/tcg/cputlb.c", [
(""" *   bits 0..14   vCPUs, the last one stands for all others and stays set
 *   bit  15      there are more places than recorded
 *   bits 16..63  up to three places: the lowest bits of the virtual page
 *                number, enough for the index in any of the TLBs; +1, and
 *                zero if not in use
""", """ *   bits 0..8    vCPUs, the last one stands for all others and stays set
 *   bit  9       there are more places than recorded
 *   bits 10..63  up to three places: the lowest bits of the virtual page
 *                number, enough for the index in any of the TLBs; +1, and
 *                zero if not in use
"""),
("""#define TLB_WRITER_CPUS   0x7fffull
#define TLB_WRITER_MORE   0x8000ull
QEMU_BUILD_BUG_ON(CPU_TLB_DYN_MAX_BITS > 15);
""", """#define TLB_WRITER_LAST   8
#define TLB_WRITER_CPUS   0x1ffull
#define TLB_WRITER_MORE   0x200ull
#define TLB_WRITER_FIRST  10
#define TLB_WRITER_BITS   18
#define TLB_WRITER_PLACE  0x3ffffull
QEMU_BUILD_BUG_ON(CPU_TLB_DYN_MAX_BITS > TLB_WRITER_BITS - 1);
"""),
("""    return 1ull << MIN(cpu->cpu_index, 14);
""", """    return 1ull << MIN(cpu->cpu_index, TLB_WRITER_LAST);
"""),
("""    uint64_t place = ((va >> TARGET_PAGE_BITS) & 0x7fff) + 1;
""", """    uint64_t place = ((va >> TARGET_PAGE_BITS) & (TLB_WRITER_PLACE >> 1)) + 1;
"""),
("""        for (int shift = 16; ; shift += 16) {
""", """        for (int shift = TLB_WRITER_FIRST; ; shift += TLB_WRITER_BITS) {
"""),
("""            x = (old >> shift) & 0xffff;
""", """            x = (old >> shift) & TLB_WRITER_PLACE;
"""),
("""    for (rec >>= 16; rec; rec >>= 16) {
        tlb_reset_dirty_range_locked(desc, &fast->table[((rec & 0xffff) - 1) & mask],
""", """    for (rec >>= TLB_WRITER_FIRST; rec; rec >>= TLB_WRITER_BITS) {
        tlb_reset_dirty_range_locked(desc, &fast->table[((rec & TLB_WRITER_PLACE) - 1) & mask],
"""),
("""    if (last < tlb_writers_pages && cpu->cpu_index < 14) {
""", """    if (last < tlb_writers_pages && cpu->cpu_index < TLB_WRITER_LAST) {
"""),
("""        desc->n_evicted /= 2;
        desc->vindex = 0;
""", """        desc->vindex = 0;
"""),
("""    if (unlikely(desc->n_evicted > tlb_n_entries(&tlb->f[TLB_F(mmu_idx)]) / 2) &&
        tlb_n_entries(&tlb->f[TLB_F(mmu_idx)]) < 1 << CPU_TLB_DYN_MAX_BITS) {
        tlb_mmu_grow(cpu, desc, &tlb->f[TLB_F(mmu_idx)]);
    }
""", """    if (unlikely(desc->n_evicted > tlb_n_entries(&tlb->f[TLB_F(mmu_idx)]) / 2)) {
        int64_t now = get_clock();

        /* ... if it loses them quickly: each one takes about a microsecond later on.  If not, the memory is worth more. */
        if (now - desc->evicted_since < (uwp_memory_left() > 400 ? 1000 : 200) * SCALE_MS &&
            tlb_n_entries(&tlb->f[TLB_F(mmu_idx)]) < 1 << CPU_TLB_DYN_MAX_BITS) {
            tlb_mmu_grow(cpu, desc, &tlb->f[TLB_F(mmu_idx)]);
        }
        desc->n_evicted = 0;
        desc->evicted_since = now;
    }
"""),
("""        desc->vfulltlb[vidx] = desc->fulltlb[index];
        desc->n_evicted++;
""", """        desc->vfulltlb[vidx] = desc->fulltlb[index];
        desc->n_evicted++;
        tlb->c.pushed++;
"""),
("""    index = tlb_index(cpu, mmu_idx, addr_page);
    te = tlb_entry(cpu, mmu_idx, addr_page);

    /*
     * Hold the TLB lock""", """    tlb->c.looked++;
    index = tlb_index(cpu, mmu_idx, addr_page);
    te = tlb_entry(cpu, mmu_idx, addr_page);

    /*
     * Hold the TLB lock"""),
("""    uint8_t round;              /* see tlb_recheck_locked() */
""", """    uint16_t round;             /* see tlb_recheck_locked() */
"""),
("""        memset(&desc->check[group << TLB_GROUP_BITS], 0, sizeof(CPUTLBCheck) << TLB_GROUP_BITS);
""", """        memset(&desc->check[group << TLB_GROUP_BITS], 0, sizeof(CPUTLBCheck) << TLB_GROUP_BITS);
        desc->group[group].used = 0;
"""),
("""/* For tlb_recheck_locked() */
static inline void tlb_set_check(""", """static inline void tlb_set_group(CPUTLBDesc *desc, size_t index, uint64_t page, uint64_t pte, bool plain)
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

/* For tlb_recheck_locked() */
static inline void tlb_set_check("""),
("""    desc->check[index].pte = full->extra.x86.pte;
}
""", """    desc->check[index].pte = full->extra.x86.pte;
    tlb_set_group(desc, index, page, full->extra.x86.pte, full->extra.x86.plain);
}
"""),
("""    desc->check = g_try_new(CPUTLBCheck, n);
""", """    desc->check = g_try_malloc(n * sizeof(CPUTLBCheck) + (n >> TLB_GROUP_BITS) * sizeof(CPUTLBGroup));
    desc->group = (CPUTLBGroup *)(desc->check + n);
"""),
("""        tmp.check[index] = old_check[i];
""", """        tmp.check[index] = old_check[i];
        if (old_check[i].page) {
            tlb_set_group(&tmp, index, old_check[i].page, old_check[i].pte,
                          x86_check_is_plain(old_check[i].page, old_check[i].pte));
        }
"""),
("""    desc->fulltlb = tmp.fulltlb;
    desc->check = tmp.check;
""", """    desc->fulltlb = tmp.fulltlb;
    desc->check = tmp.check;
    desc->group = tmp.group;
""", 2),
("""                uint64_t any, differ;

""", """                CPUTLBGroup *g = &desc->group[i * 64 + b];
                uint64_t any = g->used, differ;
                bool again = false;

"""),
("""                __builtin_prefetch(&desc->check[first + 128]);
                __builtin_prefetch(&desc->check[first + 132]);
                differ = x86_recheck_64(cpu, &desc->check[first], &any);
                differ |= any & turn;
""", """                if (unlikely(!x86_recheck_group(cpu, g, &differ))) {
                    differ = x86_recheck_64(cpu, &desc->check[first], &any);
                    again = !(round % 8);
                }
                cpu->neg.tlb.c.compared += ctpop64(any);
                differ |= any & turn;
                g->used = any & ~differ;
"""),
("""                    desc->check[n].page = 0;
                }
            }
""", """                    desc->check[n].page = 0;
                }
                if (unlikely(again)) {
                    /* Perhaps the entries that did not belong to the others are gone. */
                    uint64_t left = g->used;

                    for (g->used = 0; left; left &= left - 1) {
                        const CPUTLBCheck *k = &desc->check[first + ctz64(left)];

                        tlb_set_group(desc, first + ctz64(left), k->page, k->pte, x86_check_is_plain(k->page, k->pte));
                    }
                }
            }
"""),
("""    uint64_t turn = 0xfull << 4 * (cpu->neg.tlb.c.ctxs->cur->round++ % 16);

""", """    unsigned round = cpu->neg.tlb.c.ctxs->cur->round++;
    uint64_t turn = round % TLB_TURN ? 0 : 0xfull << 4 * (round / TLB_TURN % 16);

    cpu->neg.tlb.c.compares++;
"""),
("""/* Compare all entries of the current address space with the page tables. */
""", """/*
 * Entries that nobody uses any more have to go at some time, or each comparison takes longer and longer.  Nobody knows which
 * ones, so a sixteenth is forgotten in turns.  To look up an address again takes as long as some hundred comparisons:
 * an entry goes after 16 * TLB_TURN of them.  (It was once a sixteenth with each comparison.  A game with 150 MB in use
 * lost 2500 addresses with each one, and looked them up again.)
 */
#define TLB_TURN 20

/* Compare all entries of the current address space with the page tables. */
"""),
])
sub("include/exec/cputlb.h", [("""uint64_t x86_recheck_64(CPUState *cs, const CPUTLBCheck *k, uint64_t *used);
""", """uint64_t x86_recheck_64(CPUState *cs, const CPUTLBCheck *k, uint64_t *used);
bool x86_recheck_group(CPUState *cs, const CPUTLBGroup *g, uint64_t *differ);
bool x86_check_is_plain(uint64_t page, uint64_t pte);
""")])
sub("target/i386/tcg/system/excp_helper.c", [("""/* Is the code at @page still the one from @ram_addr?  Remember what the page tables say. */
""", """/*
 * The usual case of x86_recheck_64(): all entries are for the same 256 KB, so their entries in the page tables are neighbours,
 * too.  False: it has to be done one by one.
 */
bool x86_recheck_group(CPUState *cs, const CPUTLBGroup *g, uint64_t *differ)
{
    const uint64_t all = PG_NX_MASK | PG_USER_MASK | PG_RW_MASK;
    const uint64_t *table;
    uint64_t perm, pte, d = 0;
    int shift;

    if (g->region == -1 || !x86_fast_table(cs, cpu_env(cs), g->region << 18, &table, &perm, &pte, &shift) ||
        shift != 12 || (perm & all) != all) {
        return false;
    }
    table += (g->region & 7) * 64;
#ifdef __AVX2__
    for (int j = 0; j < 64; j += 4) {
        __m256i same = _mm256_cmpeq_epi64(_mm256_loadu_si256((const __m256i *)&table[j]),
                                          _mm256_loadu_si256((const __m256i *)&g->pte[j]));

        d |= (uint64_t)(uint32_t)_mm256_movemask_pd(_mm256_castsi256_pd(same)) << j;
    }
    *differ = g->used & ~d;
#else
    for (uint64_t u = g->used; u; u &= u - 1) {
        int j = ctz64(u);

        d |= (uint64_t)(qatomic_read(&table[j]) != g->pte[j]) << j;
    }
    *differ = d;
#endif
    return true;
}

/* Is the code at @page still the one from @ram_addr?  Remember what the page tables say. */
"""), ("""        .extra.x86 = { .pte = pte, .bits = x86_check_bits(perm, shift) },
""", """        .extra.x86 = { .pte = pte, .bits = x86_check_bits(perm, shift), .plain = x86_check_plain(pte, perm, shift) },
"""), ("""            full.extra.x86.bits = x86_check_bits(perm, shift);
""", """            full.extra.x86.bits = x86_check_bits(perm, shift);
            full.extra.x86.plain = x86_check_plain(pte, perm, shift);
"""), ("""/*
 * Which of these 64 entries differ from the page tables?""", """/* Only the last level decides about the rights, as it is for all pages of programs in Linux: see x86_recheck_group() */
static inline bool x86_check_plain(uint64_t pte, uint64_t perm, int shift)
{
    return shift == 12 &&
        x86_check_bits(perm, 12) == x86_check_bits((PG_NX_MASK | PG_USER_MASK | PG_RW_MASK) & (pte ^ PG_NX_MASK), 12);
}

/* The same for what CPUTLBCheck has */
bool x86_check_is_plain(uint64_t page, uint64_t pte)
{
    return (page & ~TARGET_PAGE_MASK) ==
        x86_check_bits((PG_NX_MASK | PG_USER_MASK | PG_RW_MASK) & (pte ^ PG_NX_MASK), 12);
}

/*
 * Which of these 64 entries differ from the page tables?""")])
s = open(ROOT + "target/i386/tcg/system/excp_helper.c").read()
s = s.replace('#include "qemu/osdep.h"\n', '#include "qemu/osdep.h"\n#ifdef __AVX2__\n#include <immintrin.h>\n#endif\n', 1)
open(ROOT + "target/i386/tcg/system/excp_helper.c", "w").write(s)

# ---- no memory for a new part of these tables: see uwp_memory_commit() in patch_qemu_memory.py
if os.path.exists(ROOT + "include/system/uwp-memory.h"):
    sub("accel/tcg/flat.c.inc", [("""    return VirtualAlloc(p, FLAT_CHUNK, MEM_COMMIT, PAGE_READWRITE);
""", """    return uwp_memory_commit(p, FLAT_CHUNK);
"""), ("""#include "qemu/units.h"
""", """#include "qemu/units.h"
#include "system/uwp-memory.h"
""")])
    sub("accel/tcg/tb-jmp-cache.c", [("""#include "exec/cpu-common.h"
""", """#include "exec/cpu-common.h"
#include "system/uwp-memory.h"
"""), ("""           VirtualAlloc((void *)(addr & -(uintptr_t)TB_LINK_PART), TB_LINK_PART, MEM_COMMIT, PAGE_READWRITE) &&
""", """           uwp_memory_commit((void *)(addr & -(uintptr_t)TB_LINK_PART), TB_LINK_PART) &&
""")])

s = open(ROOT + "accel/tcg/cputlb.c").read()
if '#include "qemu/timer.h"\n' not in s:
    s = s.replace('#include "qemu/osdep.h"\n', '#include "qemu/osdep.h"\n#include "qemu/timer.h"\n', 1)
open(ROOT + "accel/tcg/cputlb.c", "w").write(s)

if os.path.exists(ROOT + "target/i386/tcg/system/names.c.inc"):
    s = open(ROOT + "target/i386/tcg/system/excp_helper.c").read()
    a = "static void cpu_memory_line(void)\n"
    if s.count(a) != 1:
        sys.exit("reach.py: the line about memory not found")
    s = s.replace(a, """/* Addresses of programs that generated code did not know */
static void cpu_address_line(void)
{
    static uint64_t last[4];
    static int64_t then;
    uint64_t n[4] = { 0 };
    int64_t now = get_clock();
    double sec = (now - then) / 1e9;
    CPUState *cs;

    CPU_FOREACH(cs) {
        const CPUTLBCommon *c = &cs->neg.tlb.c;

        n[0] += c->looked;
        n[1] += c->pushed;
        n[2] += c->compares;
        n[3] += c->compared;
    }
    if (then && n[0] != last[0]) {
        double looks = n[2] - last[2];

        fprintf(stderr, "addresses: %.0f looked up/s, %.0f pushed out/s, %.0f times/s compared with the page tables, %.0f each time\\n",
                (n[0] - last[0]) / sec, (n[1] - last[1]) / sec, looks / sec, looks ? (n[3] - last[3]) / looks : 0);
    }
    memcpy(last, n, sizeof(last));
    then = now;
}

""" + a)
    a = "    cpu_memory_line();\n"
    if s.count(a) < 1:
        sys.exit("reach.py: the call for the line about memory not found")
    s = s.replace(a, "    cpu_address_line();\n" + a)
    a = "    int minute = 0;\n\n    rcu_register_thread();\n"
    if s.count(a) != 1:
        sys.exit("reach.py: the start of the thread not found")
    s = s.replace(a, a + "    cpu_address_line();\n")
    open(ROOT + "target/i386/tcg/system/excp_helper.c", "w").write(s)
    print("reach: the line in the log OK")
