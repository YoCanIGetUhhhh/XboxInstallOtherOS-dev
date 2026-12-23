#!/usr/bin/env python3
"""probe.py <qemu-src> (after store2.py): a group of accesses finds the end of the page with one load.

Accesses with the same base register share one check, and this check had to make sure that all of them are in the same
page: three instructions.  Behind each page of the guest's memory is a gap (gap.py), so it is enough to read the last byte
of the group: if it is in the next page, that causes an exception, and the instruction starts again without groups as
before.  If the first access is the last one in memory (as for PUSH), nothing more is needed at all.

An exception takes as long as some thousand checks.  After a few of them the block is made again with the old check; the
file with the saved code keeps both.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("probe.py: %s: expected 1 match, found %d for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("probe: %s OK" % path)


sub("include/tcg/tcg.h", [("""#define TB_CHECK_NONE   2       /* ... of a page which is not in the table */
""", """#define TB_CHECK_NONE   2       /* ... of a page which is not in the table */
#define TB_CHECK_GROUP  4       /* groups of accesses do it often */
""")])

sub("tcg/i386/tcg-target.c.inc", [
("""    if (s->range_checks & TB_CHECK_NONE) {
        /* The next check does not find this if the access goes over the end of a page. */
""", """    if (!a_mask && !(s->range_checks & TB_CHECK_GROUP) &&
        !(x86_align_mask(s, get_memop(oi)))) {
        /*
         * More than one access: if the last byte is not in the same page, it is
         * in the gap.  tcg_flat_exception() expects this load, or the first
         * access, directly behind the jump.
         */
        tcg_out_jcc_slow(s, l, 0, JCC_JL);
        if (hi != size - 1) {
            /* test [g + disp + hi], al */
            tcg_out_modrm_offset(s, OPC_TESTB, TCG_REG_EAX, g, disp + hi);
        }
        return;
    }
    if (s->range_checks & TB_CHECK_NONE) {
        /* The next check does not find this if the access goes over the end of a page. */
"""),
("""#define OPC_TESTL	(0x85)
""", """#define OPC_TESTL	(0x85)
#define OPC_TESTB	(0x84)
"""),
])

sub("accel/tcg/flat.c.inc", [
("""    if (crossing) {
        tcg_flat_crossing_check = addr - ram_gapped_start < ram_gapped_size ? TB_CHECK_RANGE : TB_CHECK_NONE;
        qatomic_set(&tcg_flat_crossing, *pc);
    }
""", """    if (crossing) {
        /* The slow path of a single access begins with a call, see tcg_out_x86_group_slow(). */
        if (addr - ram_gapped_start >= ram_gapped_size) {
            tcg_flat_crossing_check = TB_CHECK_NONE;
            qatomic_set(&tcg_flat_crossing, *pc);
        } else if (p[0] == 0xe8 || flat_group_often(*pc)) {
            tcg_flat_crossing_check = p[0] == 0xe8 ? TB_CHECK_RANGE : TB_CHECK_GROUP;
            qatomic_set(&tcg_flat_crossing, *pc);
        }
        if (qatomic_read(&tcg_flat_crossing) && current_cpu) {
            /* Do not wait for the next interrupt: a loop can do this thousands of times until then. */
            qatomic_set(&current_cpu->neg.icount_decr.u16.high, -1);
        }
    }
"""),
("""/*
 * An access was not possible: @addr in the host, by the instruction at *@pc.
 * Called from the handler for exceptions.
 */
""", """/* Has the group of accesses at @pc been in two pages some times? */
#define FLAT_GROUP_TIMES    4
static bool flat_group_often(uintptr_t pc)
{
    static struct {
        uint32_t pc, n;
    } seen[4096];
    unsigned i = pc * 0x9e3779b97f4a7c15ull >> 52;

    if (qatomic_read(&seen[i].pc) != (uint32_t)pc) {
        qatomic_set(&seen[i].pc, (uint32_t)pc);
        qatomic_set(&seen[i].n, 0);
    }
    qatomic_set(&seen[i].n, qatomic_read(&seen[i].n) + 1);
    return qatomic_read(&seen[i].n) >= FLAT_GROUP_TIMES;
}

/*
 * An access was not possible: @addr in the host, by the instruction at *@pc.
 * Called from the handler for exceptions.
 */
"""),
])

sub("accel/tcg/translate-all.c", [
("""/* Which blocks need more checks (2 bits, TB_CHECK_x), by a hash of their place */
static unsigned long tb_crossing[BITS_TO_LONGS(2 << 20)];
""", """/* Which blocks need more checks (4 bits, TB_CHECK_x), by a hash of their place */
static unsigned long tb_crossing[BITS_TO_LONGS(4 << 20)];
"""),
("""    h = tb_crossing_hash(phys_pc) * 2;
    return (qatomic_read(&tb_crossing[BIT_WORD(h)]) >> (h % BITS_PER_LONG)) & 3;
""", """    h = tb_crossing_hash(phys_pc) * 4;
    return (qatomic_read(&tb_crossing[BIT_WORD(h)]) >> (h % BITS_PER_LONG)) & 7;
"""),
("""    if (!tb || (tb->range_checks & check)) {
        return;
    }
""", """    if (!tb) {
        return;
    }
    if (tb->range_checks & check) {
        /* It has this check already, so it is the other kind: alone, or the first one of a group. */
        check ^= TB_CHECK_RANGE | TB_CHECK_GROUP;
        if (check & TB_CHECK_NONE || tb->range_checks & check) {
            return;
        }
    }
"""),
("""        set_bit_atomic(tb_crossing_hash(phys_pc) * 2 + (check >> 1), tb_crossing);
        tb_supersede(tb);
""", """        set_bit_atomic(tb_crossing_hash(phys_pc) * 4 + (check >> 1), tb_crossing);
        /* After the next start, the data can be elsewhere: try the one without a check for groups again. */
        tb_supersede(tb, check == TB_CHECK_GROUP ? TB_SUPERSEDED_NOW : TB_SUPERSEDED);
"""),
("""        /* One with more checks was made because it needs them. */
        if (!best || tb->range_checks > best->range_checks) {
            best = tb;
        }
""", """        /* One with more checks was made because it needs them, but for groups. */
        if (!best || (tb->range_checks ^ TB_CHECK_GROUP) > (best->range_checks ^ TB_CHECK_GROUP)) {
            best = tb;
        }
"""),
])
sub("include/exec/translation-block.h", [("""    bool superseded;
""", """#define TB_SUPERSEDED       1
#define TB_SUPERSEDED_NOW   2   /* until the next start */
    uint8_t superseded;
""")])
sub("accel/tcg/tb-maint.c", [
("""void tb_supersede(TranslationBlock *tb)
""", """void tb_supersede(TranslationBlock *tb, int how)
"""),
("""    qatomic_set(&tb->superseded, true);
""", """    qatomic_set(&tb->superseded, how);
"""),
])
sub("tcg/store.c.inc", [("""        if (tb->superseded) {
            tb->key = 0;
        }
""", """        if (tb->superseded == TB_SUPERSEDED) {
            tb->key = 0;
        }
        tb->superseded = 0;
""")])
s = open(ROOT + "accel/tcg/tb-internal.h").read()
if s.count("void tb_supersede(TranslationBlock *tb);") != 1:
    sys.exit("probe.py: tb-internal.h")
open(ROOT + "accel/tcg/tb-internal.h", "w").write(s.replace("void tb_supersede(TranslationBlock *tb);", "void tb_supersede(TranslationBlock *tb, int how);"))
