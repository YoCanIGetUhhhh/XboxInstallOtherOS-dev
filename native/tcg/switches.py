#!/usr/bin/env python3
"""switches.py <qemu-src> (after areas.py): what does a switch between programs cost?

The log says in the line "addresses" how often the address space changes, how long that takes (each 16th one is measured) and how often
the next one is not among those that the CPU still remembers.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("switches.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("switches: %s OK" % path)


sub("include/hw/core/cpu.h", [("""    uint64_t looked, pushed, compares, compared;
""", """    uint64_t looked, pushed, compares, compared;
    uint64_t switches;          /* changes of the address space */
    uint64_t unknown;           /* those to one that was not known (any more) */
    uint64_t switch_ticks[2];   /* for each 16th one: 1: to one that was not known */
    uint64_t switch_seen[2];
""")])

sub("accel/tcg/cputlb.c", [("""void tlb_switch_context(CPUState *cpu, uint32_t tag, bool keep, uint64_t from,
                        uint64_t root, uint16_t idxmap)
{
""", """static bool tlb_switch_to(CPUState *cpu, uint32_t tag, bool keep, uint64_t from, uint64_t root, uint16_t idxmap);

void tlb_switch_context(CPUState *cpu, uint32_t tag, bool keep, uint64_t from,
                        uint64_t root, uint16_t idxmap)
{
    CPUTLBCommon *c = &cpu->neg.tlb.c;

    if (unlikely(!(++c->switches % 16))) {
        int64_t t = cpu_get_host_ticks();
        bool fresh = tlb_switch_to(cpu, tag, keep, from, root, idxmap);

        c->switch_ticks[fresh] += cpu_get_host_ticks() - t;
        c->switch_seen[fresh]++;
        c->unknown += fresh;
        return;
    }
    c->unknown += tlb_switch_to(cpu, tag, keep, from, root, idxmap);
}

/* True: it was not known (any more) */
static bool tlb_switch_to(CPUState *cpu, uint32_t tag, bool keep, uint64_t from, uint64_t root, uint16_t idxmap)
{
"""), ("""        if (next == cur) {
            tb_ras_clear(cpu);
        }
        tlb_recheck_list(cpu, &cs->session_code, false, 512);
    }
""", """        if (next == cur) {
            tb_ras_clear(cpu);
        }
        tlb_recheck_list(cpu, &cs->session_code, false, 512);
    }
    return fresh;
""")])

sub("target/i386/tcg/system/excp_helper.c", [("""    static uint64_t last[4];
    static int64_t then;
    uint64_t n[4] = { 0 };
""", """    static uint64_t last[10];
    static int64_t then;
    uint64_t n[10] = { 0 }, d[10];
"""), ("""        n[3] += c->compared;
    }
""", """        n[3] += c->compared;
        n[4] += c->switches;
        n[5] += c->unknown;
        for (int i = 0; i < 2; i++) {
            n[6 + i] += c->switch_ticks[i];
            n[8 + i] += c->switch_seen[i];
        }
    }
    for (int i = 0; i < 10; i++) {
        d[i] = n[i] - last[i];
    }
"""), ("""        fprintf(stderr, "addresses: %.0f looked up/s, %.0f pushed out/s, %.0f times/s compared with the page tables, %.0f each time\\n",
                (n[0] - last[0]) / sec, (n[1] - last[1]) / sec, looks / sec, looks ? (n[3] - last[3]) / looks : 0);
""", """        fprintf(stderr, "addresses: %.0f looked up/s, %.0f pushed out/s, %.0f times/s compared with the page tables, %.0f each time; "
                "%.0f changes of the address space/s (%.0f ticks), %.0f/s to one that was not known (%.0f ticks)\\n",
                (n[0] - last[0]) / sec, (n[1] - last[1]) / sec, looks / sec, looks ? (n[3] - last[3]) / looks : 0,
                d[4] / sec, d[8] ? (double)d[6] / d[8] : 0, d[5] / sec, d[9] ? (double)d[7] / d[9] : 0);
""")])
