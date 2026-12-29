#!/usr/bin/env python3
"""reach.py <qemu-src> (after writers.py): the addresses of a program that uses much memory are not looked up again and again.

The table behind the generated code had 16384 entries for each address space, enough for 64 MB.  A game of 2006 walks
through hundreds of MB for each picture: two of three accesses to another page threw away an entry that was needed soon
after, and an access like that takes 150 to 350 ns in place of 30.  The table grows to 131072 entries now, if a program
needs it (12 MB; only then, and only if there is memory).

The list of places that may write to a page (tlb_writers) has room for the larger numbers: 18 bits in place of 16.
"""
import os, sys

ROOT = sys.argv[1].rstrip("/") + "/"
BITS = int(os.environ.get("REACHBITS", "17"))


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("reach.py: %s: expected 1 match, found %d for:\n%s" % (path, n, old))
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
])
