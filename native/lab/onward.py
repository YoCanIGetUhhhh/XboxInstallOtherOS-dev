#!/usr/bin/env python3
"""onward.py <qemu-src> (after signedcc.py): a block goes on behind a conditional jump forward.

QEMU ends each block at the first jump, after five or six instructions of the guest.  But seven of ten conditional jumps
forward do not jump, and compilers put the usual way behind them.  So now the block goes on there.  The jump itself is an
additional exit of the block, linked to the block at its target like the ones at the end.  Values stay in registers, one
check is enough for accesses on both sides of the jump, there are fewer blocks to look for, and the code that runs is in
one piece.

Only if nothing at the target of the jump reads the flags, so that they do not have to be stored for it.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("onward.py: %s: expected 1 match, found %d for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("onward: %s OK" % path)


sub("include/exec/translation-block.h", [
("""#define TB_AHEAD_MAX      3
""", """#define TB_AHEAD_MAX      6
"""),
("""     * setting one of the jump targets (or patching the jump instruction). Only
     * two of such jumps are supported.
     */
#define TB_JMP_OFFSET_INVALID 0xffff /* indicates no jump generated */
    uint16_t jmp_insn_offset[2];  /* offset of direct jump insn */
    int32_t jmp_reset_offset[2];  /* offset of original jump target */
""", """     * setting one of the jump targets (or patching the jump instruction).
     * There are two of them at the end of the block, and up to TB_SIDE_EXITS
     * at conditional jumps in it, see tb_exit_index().
     */
#define TB_SIDE_EXITS     3
#define TB_EXITS          (2 + TB_SIDE_EXITS)
#define TB_JMP_OFFSET_INVALID 0xffff /* indicates no jump generated */
    uint16_t jmp_insn_offset[TB_EXITS]; /* offset of direct jump insn */
    int32_t jmp_reset_offset[TB_EXITS]; /* offset of original jump target */
"""),
("""    uint32_t jmp_list_next[2];
""", """    uint32_t jmp_list_next[TB_EXITS];
"""),
("""    uint32_t jmp_dest[2];
""", """    uint32_t jmp_dest[TB_EXITS];
"""),
])
sub("include/tcg/tcg.h", [
("""#define TB_EXIT_MASK      3
""", """#define TB_EXIT_MASK      7
"""),
("""#define TB_EXIT_REQUESTED 3
""", """#define TB_EXIT_REQUESTED 3
/* At a conditional jump in the block; 2 is for tb_link_miss() */
#define TB_EXIT_SIDE      4

/* The index for TranslationBlock.jmp_insn_offset[] etc. */
static inline unsigned tb_exit_index(unsigned tb_exit)
{
    return tb_exit < TB_EXIT_SIDE ? tb_exit : tb_exit - TB_EXIT_SIDE + 2;
}
"""),
("""    uint32_t ahead[3];
""", """    uint32_t ahead[6];
"""),
("""    uint8_t goto_tb;    /* see tcg_find_linked_goto_tb() */
""", """    uint8_t goto_tb;    /* see tcg_find_linked_goto_tb() */
    bool far;           /* the target can be anywhere in the block */
"""),
])
sub("tcg/tcg.c", [
("""    for (int i = 0; i < 20; i++) {
        op = QTAILQ_NEXT(op, link);
        if (!op) {
            return;
        }
        if (op->opc == INDEX_op_set_label""", """    for (int i = 0; i < 20 || l->far; i++) {
        op = QTAILQ_NEXT(op, link);
        if (!op) {
            return;
        }
        if (op->opc == INDEX_op_set_label"""),
("""    tb->jmp_reset_offset[0] = TB_JMP_OFFSET_INVALID;
    tb->jmp_reset_offset[1] = TB_JMP_OFFSET_INVALID;
    tb->jmp_insn_offset[0] = TB_JMP_OFFSET_INVALID;
    tb->jmp_insn_offset[1] = TB_JMP_OFFSET_INVALID;
""", """    for (i = 0; i < TB_EXITS; i++) {
        tb->jmp_reset_offset[i] = TB_JMP_OFFSET_INVALID;
        tb->jmp_insn_offset[i] = TB_JMP_OFFSET_INVALID;
    }
"""),
])
sub("tcg/tcg-op.c", [("""    /* We only support two chained exits.  */
    tcg_debug_assert(idx <= TB_EXIT_IDXMAX);
""", """    tcg_debug_assert(idx < TB_EXITS);
""")])
sub("accel/tcg/cpu-exec.c", [
("""    if (*tb_exit > TB_EXIT_IDX1) {
""", """    if (*tb_exit == TB_EXIT_REQUESTED) {
"""),
("""                tb_add_jump(last_tb, tb_exit, tb);
""", """                tb_add_jump(last_tb, tb_exit_index(tb_exit), tb);
"""),
])
sub("accel/tcg/tb-maint.c", [
("""    for (n = (head) & 1, tb = tb_from_ref(head);                        \\
""", """    for (n = (head) & 7, tb = tb_from_ref(head);                        \\
"""),
("""    *n = ref & 1;
    return tb_from_ref(ref);
""", """    *n = ref & 7;
    return tb_from_ref(ref);
"""),
("""        tb_evict_jump(tb, 0, start, end);
        tb_evict_jump(tb, 1, start, end);
""", """        for (int i = 0; i < TB_EXITS; i++) {
            tb_evict_jump(tb, i, start, end);
        }
"""),
("""    /* suppress this TB from the two jump lists */
    tb_remove_from_jmp_list(tb, 0);
    tb_remove_from_jmp_list(tb, 1);
""", """    /* suppress this TB from the jump lists */
    for (int n = 0; n < TB_EXITS; n++) {
        tb_remove_from_jmp_list(tb, n);
    }
"""),
("""    for (int n = 0; n < 2; n++) {
        if (tb->jmp_insn_offset[n] != TB_JMP_OFFSET_INVALID) {
""", """    for (int n = 0; n < TB_EXITS; n++) {
        if (tb->jmp_insn_offset[n] != TB_JMP_OFFSET_INVALID) {
"""),
])
sub("accel/tcg/translate-all.c", [("""    tb->jmp_list_next[0] = 0;
    tb->jmp_list_next[1] = 0;
    tb->jmp_dest[0] = 0;
    tb->jmp_dest[1] = 0;
    for (int n = 0; n < 2; n++) {
        if (tb->jmp_insn_offset[n] != TB_JMP_OFFSET_INVALID) {
""", """    for (int n = 0; n < TB_EXITS; n++) {
        tb->jmp_list_next[n] = 0;
        tb->jmp_dest[n] = 0;
        if (tb->jmp_insn_offset[n] != TB_JMP_OFFSET_INVALID) {
""")])
sub("tcg/store.c.inc", [("""        tb->jmp_list_next[0] = tb->jmp_list_next[1] = 0;
        tb->jmp_dest[0] = tb->jmp_dest[1] = 0;
""", """        for (int n = 0; n < TB_EXITS; n++) {
            tb->jmp_list_next[n] = 0;
            tb->jmp_dest[n] = 0;
        }
""")])

# ---------------------------------------------------------------------------------------------------------------------
sub("target/i386/tcg/translate.c", [
("""    bool eip_page_only;    /* see gen_pcrel_tl() */
""", """    bool eip_page_only;    /* see gen_pcrel_tl() */
    /* Conditional jumps in the block: see gen_side_exit() */
    int nb_side;
    struct {
        TCGLabel *label;
        int ofs;           /* of the target, in the page */
    } side[TB_SIDE_EXITS];
"""),
("""    dc->eip_page_only = gen_eip_page_only(dc);
""", """    dc->eip_page_only = gen_eip_page_only(dc);
    dc->nb_side = 0;
"""),
("""    case DISAS_JUMP:
        gen_eob(dc, dc->base.is_jmp);
        break;
    default:
        g_assert_not_reached();
    }
}
""", """    case DISAS_JUMP:
        gen_eob(dc, dc->base.is_jmp);
        break;
    default:
        g_assert_not_reached();
    }

    for (int i = 0; i < dc->nb_side; i++) {
        gen_set_label(dc->side[i].label);
        tcg_gen_goto_tb(2 + i);
        tcg_gen_exit_page(TB_EXIT_SIDE + i, dc->side[i].ofs);
    }
}
"""),
])
sub("target/i386/tcg/emit.c.inc", [
("""static void gen_Jcc(DisasContext *s, X86DecodedInsn *decode)
{
    TCGLabel *label = gen_new_label();
""", """/*
 * Can the block go on behind this conditional jump?  The jump is an exit of its
 * own then: code at the end of the block, see i386_tr_tb_stop().
 */
#define SIDE_EXIT_MAX_INSNS     64

static bool gen_side_exit(DisasContext *s, int cond, int diff)
{
#ifdef CONFIG_USER_ONLY
    return false;
#else
    target_ulong target = s->pc + diff;
    TCGLabel *label;

    if (diff <= 0 || s->nb_side == TB_SIDE_EXITS || s->dflag == MO_16 || !s->jmp_opt ||
        !gen_eip_page_only(s) || (tb_cflags(s->base.tb) & CF_NOIRQ) ||
        s->base.num_insns >= MIN(SIDE_EXIT_MAX_INSNS, s->base.max_insns) ||
        tb_page_addr1(s->base.tb) != -1 || !translator_is_same_page(&s->base, s->pc) ||
        !translator_use_goto_tb(&s->base, target) || !flags_dead_at(s, target)) {
        return false;
    }
    label = gen_new_label();
    label->far = true;
    gen_jcc_noeob(s, cond, label);
    /* The flags are only needed if the jump is not taken. */
    tcg_branch_drops_lazy();
    s->side[s->nb_side].label = label;
    s->side[s->nb_side].ofs = target & ~TARGET_PAGE_MASK;
    s->nb_side++;
    return true;
#endif
}

static void gen_Jcc(DisasContext *s, X86DecodedInsn *decode)
{
    TCGLabel *label;
"""),
("""    gen_bnd_jmp(s);
    if (flags_dead_at(s, s->pc) &&
        flags_dead_at(s, s->pc + decode->immediate)) {
        gen_jcc_noeob(s, cond, label);
""", """    gen_bnd_jmp(s);
    if (gen_side_exit(s, cond, decode->immediate)) {
        return;
    }
    label = gen_new_label();
    if (flags_dead_at(s, s->pc) &&
        flags_dead_at(s, s->pc + decode->immediate)) {
        gen_jcc_noeob(s, cond, label);
"""),
])
