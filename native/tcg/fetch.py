#!/usr/bin/env python3
"""fetch.py <qemu-src> (after inherit.py): all places that a new entry of the TLB needs are fetched at once.

To enter one address the engine touches about 14 places in 12 different pages of the host's memory: the entry, its details, the copy
for comparisons, the group, the flat tables for reads and writes (for this page and for the one that is pushed out), the list of who
may write to the page, the last level of the page tables.  Hardly any of them is in the caches of the CPU, and one was asked for after
the other.  On the Xbox (4 MB of L3 cache for 4 cores, graphics memory with a long way) that took 1.7 us, five times as long as on
the test machines: 11 to 16 % of all CPU time in his games.

Now all places are asked for as soon as the address is known, so the memory delivers them at the same time.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("fetch.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("fetch: %s OK" % path)


sub("accel/tcg/cputlb.c", [("""/* The same as tlb_set_page_full() for a page from tlb_plain_ram(). */
""", """static inline void flat_fetch(const CPUTLBDesc *desc, const CPUTLBEntry *te, bool wr)
{
    uint64_t tag = wr ? te->addr_write : te->addr_read;

    if (flat_entry_ok(te, tag)) {
        __builtin_prefetch(&desc->flat[wr][flat_page(tag)], 1);
    }
}

void tlb_fetch_entry(CPUState *cpu, int mmu_idx, vaddr addr);

/* This page will be entered: see native/tcg/fetch.py. */
void tlb_fetch_entry(CPUState *cpu, int mmu_idx, vaddr addr)
{
    const CPUTLBDesc *desc = cpu->neg.tlb.d[mmu_idx];
    size_t index = tlb_index(cpu, mmu_idx, addr);
    const CPUTLBGroup *g = &desc->group[index >> TLB_GROUP_BITS];
    const CPUTLBEntry *old = &desc->vtable[desc->vindex % CPU_VTLB_SIZE];
    int64_t n = (int64_t)addr >> TARGET_PAGE_BITS;

    __builtin_prefetch(&cpu->neg.tlb.f[TLB_F(mmu_idx)].table[index], 1);
    __builtin_prefetch(&desc->fulltlb[index], 1);
    __builtin_prefetch((const char *)&desc->fulltlb[index + 1] - 1, 1);
    __builtin_prefetch(&desc->check[index], 1);
    __builtin_prefetch(g, 1);
    __builtin_prefetch(&g->pte[index % 64], 1);
    if (desc->flat[0] && n < FLAT_HALF && n >= -FLAT_HALF) {
        __builtin_prefetch(&desc->flat[0][n], 1);
        __builtin_prefetch(&desc->flat[1][n], 1);
        flat_fetch(desc, old, false);
        flat_fetch(desc, old, true);
    }
}

/* The same as tlb_set_page_full() for a page from tlb_plain_ram(). */
"""), ("""    if (full->prot & PAGE_WRITE) {
        if (cpu_physical_memory_is_clean(ram_addr)) {
            write_flags |= TLB_NOTDIRTY;
        } else {
            direct_write = true;
        }
    }
    tlb_install(""", """    if (full->prot & PAGE_WRITE) {
        __builtin_prefetch(&tlb_writers[ram_addr >> TARGET_PAGE_BITS], 1);
        if (cpu_physical_memory_is_clean(ram_addr)) {
            write_flags |= TLB_NOTDIRTY;
        } else {
            direct_write = true;
        }
    }
    tlb_install(""")])

s = open(ROOT + "target/i386/tcg/system/excp_helper.c").read()
a = "/* The usual case of x86_cpu_tlb_fill().  Otherwise return false and let mmu_translate() do it. */\n"
b = """    if (!x86_fast_walk(cs, env, addr, &pte, &perm, &shift)) {
        return false;
    }
    need = access_type"""
if s.count(a) != 1 or s.count(b) != 1:
    sys.exit("fetch.py: excp_helper.c")
s = s.replace(a, "void tlb_fetch_entry(CPUState *cpu, int mmu_idx, vaddr addr);    /* accel/tcg/cputlb.c */\n\n" + a)
s = s.replace(b, "    tlb_fetch_entry(cs, mmu_idx, addr);\n" + b)
open(ROOT + "target/i386/tcg/system/excp_helper.c", "w").write(s)
print("fetch: excp_helper.c OK")

# ---- the log: how long it takes (each 64th one is measured), and whose entries are pushed out
sub("include/hw/core/cpu.h", [("""    uint64_t gone_one, gone_told, gone_all;""", """    uint64_t fills, fill_ticks, fill_seen;      /* addresses looked up, ticks for @fill_seen of them */
    uint64_t pushed_low, pushed_kernel;         /* of @pushed: programs with 32 bits (below 4 GB), the kernel */
    uint64_t gone_one, gone_told, gone_all;""")])

sub("accel/tcg/cputlb.c", [("""        desc->n_evicted++;
        tlb->c.pushed++;
""", """        desc->n_evicted++;
        tlb->c.pushed++;
        {
            uint64_t page = tlb_untag(tv->addr_read != -1 ? tv->addr_read : tv->addr_write != -1 ? tv->addr_write : tv->addr_code);

            tlb->c.pushed_low += page < 1ull << 32;
            tlb->c.pushed_kernel += page >> 63;
        }
""")])

s = open(ROOT + "target/i386/tcg/system/excp_helper.c").read()
for a, b in (("""    if (likely(x86_fast_tlb_fill(cs, env, addr, access_type, mmu_idx))) {
        return true;
    }
""", """    if (unlikely(!(++cs->neg.tlb.c.fills % 64))) {
        int64_t t = cpu_get_host_ticks();

        if (x86_fast_tlb_fill(cs, env, addr, access_type, mmu_idx)) {
            cs->neg.tlb.c.fill_ticks += cpu_get_host_ticks() - t;
            cs->neg.tlb.c.fill_seen++;
            return true;
        }
    } else if (likely(x86_fast_tlb_fill(cs, env, addr, access_type, mmu_idx))) {
        return true;
    }
"""), ("""    static uint64_t last[13];
    static int64_t then;
    uint64_t n[13] = { 0 }, d[13];
""", """    static uint64_t last[17];
    static int64_t then;
    uint64_t n[17] = { 0 }, d[17];
"""), ("""        n[12] += c->gone_all;
""", """        n[12] += c->gone_all;
        n[13] += c->fill_ticks;
        n[14] += c->fill_seen;
        n[15] += c->pushed_low;
        n[16] += c->pushed_kernel;
"""), ("""        fprintf(stderr, "addresses: %.0f looked up/s, %.0f pushed out/s, %.0f times/s compared""",
       """        fprintf(stderr, "addresses: %.0f looked up/s (%.0f ticks), %.0f pushed out/s (%.0f of programs with 32 bits, %.0f of the kernel), %.0f times/s compared"""),
             ("""                (n[0] - last[0]) / sec, (n[1] - last[1]) / sec, looks / sec, looks ? (n[3] - last[3]) / looks : 0,
""", """                (n[0] - last[0]) / sec, d[14] ? (double)d[13] / d[14] : 0, (n[1] - last[1]) / sec, d[15] / sec, d[16] / sec,
                looks / sec, looks ? (n[3] - last[3]) / looks : 0,
""")):
    if s.count(a) != 1:
        sys.exit("fetch.py: excp_helper.c: found %d of:\n%s" % (s.count(a), a))
    s = s.replace(a, b)
open(ROOT + "target/i386/tcg/system/excp_helper.c", "w").write(s)
print("fetch: the log OK")
