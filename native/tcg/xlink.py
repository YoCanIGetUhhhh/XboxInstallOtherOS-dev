#!/usr/bin/env python3
"""xlink.py <qemu-src> (after ras.py): direct jumps to other guest pages are linked directly.

QEMU only links jumps within one guest page, since another page can be mapped to something else.  Here each jump to
another page has a number.  A jump cache remembers for which numbers the current mapping of the target page has been
checked since the last flush; generated code compares one word before it follows the direct jump.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("xlink.py: %s: expected 1 match, found %d for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("xlink: %s OK" % path)


sub("accel/tcg/tb-jmp-cache.h", [
("""typedef struct CPUJumpCache {
""", """/*
 * Links: direct jumps to other pages.  Each has a number, and always goes to
 * blocks of the same physical page, see tb_link_miss().  For a jump cache,
 * the link is valid if its word is the same as @link_epoch.
 */
#define TB_LINK_CHUNK_BITS  12
#define TB_LINK_CHUNKS      128
#define TB_LINK_MAX         (TB_LINK_CHUNKS << TB_LINK_CHUNK_BITS)
#define TB_LINK_MAP_BITS    10

typedef struct CPUJumpCache {
"""),
("""    unsigned next_way;
} CPUJumpCache;
""", """    unsigned next_way;
    bool links_used;
    uint32_t link_epoch;
    uint32_t *links[TB_LINK_CHUNKS];
    /* pages with targets of valid links */
    uint64_t link_pages[1 << (TB_JC_FILTER_BITS - 6)];
    /* what has been found out about them in this epoch */
    struct {
        vaddr page;
        uint32_t phys;
        uint32_t epoch;
    } link_map[1 << TB_LINK_MAP_BITS];
} CPUJumpCache;
"""),
("""void tb_ras_init(CPUState *cpu);
""", """void tb_ras_init(CPUState *cpu);

/* A new number, or 0 if there are none */
uint32_t tb_link_new(void);
void tb_link_reset_all(void);
/* Can the link go to blocks of this page? */
bool tb_link_page_ok(uint32_t id, tb_page_addr_t phys);
void tb_link_set_valid(CPUState *cpu, int slot, uint32_t id, vaddr pc);
/* Without a lookup: true if @pc is known to be in the page of this link. */
bool tb_link_try_valid(CPUState *cpu, int slot, uint32_t id, vaddr pc);
"""),
])
sub("accel/tcg/tb-jmp-cache.c", [
("""static CPUJumpCache *tb_jc_new(void)
{
""", """static uint32_t tb_link_none[1 << TB_LINK_CHUNK_BITS];
static uint32_t tb_link_page[TB_LINK_MAX];
static uint32_t tb_link_last;

uint32_t tb_link_new(void)
{
    if (qatomic_read(&tb_link_last) < TB_LINK_MAX - 1) {
        uint32_t id = qatomic_inc_fetch(&tb_link_last);

        if (id < TB_LINK_MAX) {
            return id;
        }
    }
    return 0;
}

/* With all blocks removed and all jump caches cleared */
void tb_link_reset_all(void)
{
    memset(tb_link_page, 0, MIN(tb_link_last + 1, TB_LINK_MAX) *
                            sizeof(tb_link_page[0]));
    tb_link_last = 0;
}

bool tb_link_page_ok(uint32_t id, tb_page_addr_t phys)
{
    uint32_t page = (phys >> TARGET_PAGE_BITS) + 1;
    uint32_t old = qatomic_read(&tb_link_page[id]);

    if (!old) {
        old = qatomic_cmpxchg(&tb_link_page[id], 0, page);
    }
    return !old || old == page;
}

static inline uint32_t tb_jc_filter_hash(vaddr page)
{
    return ((uint32_t)(page >> TARGET_PAGE_BITS) * TB_JC_HASH_MUL)
           >> (32 - TB_JC_FILTER_BITS);
}

static inline uint32_t tb_link_map_hash(vaddr page)
{
    return ((uint32_t)(page >> TARGET_PAGE_BITS) * TB_JC_HASH_MUL)
           >> (32 - TB_LINK_MAP_BITS);
}

static void tb_link_mark(CPUJumpCache *jc, uint32_t id)
{
    uint32_t **chunk = &jc->links[id >> TB_LINK_CHUNK_BITS];

    if (*chunk == tb_link_none) {
        *chunk = g_new0(uint32_t, 1 << TB_LINK_CHUNK_BITS);
    }
    (*chunk)[id & ((1 << TB_LINK_CHUNK_BITS) - 1)] = jc->link_epoch;
}

void tb_link_set_valid(CPUState *cpu, int slot, uint32_t id, vaddr pc)
{
    CPUJumpCache *jc = cpu->tb_jmp_cache[slot];
    uint32_t h = tb_jc_filter_hash(pc), m = tb_link_map_hash(pc);

    jc->links_used = true;
    jc->link_pages[h / 64] |= 1ull << (h % 64);
    jc->link_map[m].page = pc & TARGET_PAGE_MASK;
    jc->link_map[m].phys = tb_link_page[id];
    jc->link_map[m].epoch = jc->link_epoch;
    tb_link_mark(jc, id);
}

bool tb_link_try_valid(CPUState *cpu, int slot, uint32_t id, vaddr pc)
{
    CPUJumpCache *jc = cpu->tb_jmp_cache[slot];
    uint32_t m = tb_link_map_hash(pc);

    if (jc->link_map[m].epoch != jc->link_epoch ||
        jc->link_map[m].page != (pc & TARGET_PAGE_MASK) ||
        jc->link_map[m].phys != qatomic_read(&tb_link_page[id])) {
        return false;
    }
    tb_link_mark(jc, id);
    return true;
}

static void tb_jc_clear_links(CPUJumpCache *jc)
{
    if (!jc->links_used) {
        return;
    }
    jc->links_used = false;
    memset(jc->link_pages, 0, sizeof(jc->link_pages));
    if (unlikely(++jc->link_epoch == 0)) {
        for (int i = 0; i < TB_LINK_CHUNKS; i++) {
            if (jc->links[i] != tb_link_none) {
                memset(jc->links[i], 0, sizeof(tb_link_none));
            }
        }
        memset(jc->link_map, 0, sizeof(jc->link_map));
        jc->link_epoch = 1;
    }
}

static CPUJumpCache *tb_jc_new(void)
{
"""),
("""    jc->next_way = 0;
    return jc;
""", """    jc->next_way = 0;
    jc->links_used = false;
    jc->link_epoch = 1;
    for (int i = 0; i < TB_LINK_CHUNKS; i++) {
        jc->links[i] = tb_link_none;
    }
    memset(jc->link_pages, 0, sizeof(jc->link_pages));
    memset(jc->link_map, 0, sizeof(jc->link_map));
    return jc;
"""),
("""void tb_jc_clear(CPUJumpCache *jc)
{
    int n = 0;

""", """void tb_jc_clear(CPUJumpCache *jc)
{
    int n = 0;

    tb_jc_clear_links(jc);
"""),
("""    if (likely(!tb_jc_filter_test(jc, page))) {
        return;
    }
""", """    if (likely(!tb_jc_filter_test(jc, page))) {
        return;
    }
    {
        uint32_t h = tb_jc_filter_hash(page);

        if ((jc->link_pages[h / 64] >> (h % 64)) & 1) {
            tb_jc_clear_links(jc);
        }
    }
"""),
])

sub("accel/tcg/tb-maint.c", [("""    qht_reset_size(&tb_ctx.htable, CODE_GEN_HTABLE_SIZE);
    tb_remove_all();
""", """    qht_reset_size(&tb_ctx.htable, CODE_GEN_HTABLE_SIZE);
    tb_remove_all();
    tb_link_reset_all();
""")])

sub("accel/tcg/cpu-exec.c", [("""/* Return the current PC from CPU, which may be cached in TB. */
static vaddr log_pc(""", """static inline void tb_add_jump(TranslationBlock *tb, int n,
                               TranslationBlock *tb_next);

/*
 * A direct jump to another page (exit @last_n & TB_EXIT_MASK of the block) is
 * not linked, or it is not known whether the target page is still the same in
 * this address space.  Return where to go now.
 */
const void *tb_link_miss(CPUArchState *env, uintptr_t last_n, uint32_t id)
{
    CPUState *cpu = env_cpu(env);
    TranslationBlock *last =
        tcg_splitwx_to_rw((const void *)(last_n & ~(uintptr_t)TB_EXIT_MASK));
    TranslationBlock *tb;
    int n = last_n & TB_EXIT_MASK;
    vaddr pc;
    uint64_t cs_base;
    uint32_t flags, cflags;

    /* See helper_lookup_tb_ptr() */
    cpu->neg.can_do_io = true;
    if (unlikely((int32_t)qatomic_read(&cpu->neg.icount_decr.u32) < 0)) {
        return tcg_code_gen_epilogue;
    }
    cpu_get_tb_cpu_state(env, &pc, &cs_base, &flags);
    cflags = curr_cflags(cpu);

    /* The usual case: other links to this page have been checked. */
    tb = (TranslationBlock *)qatomic_read(&last->jmp_dest[n]);
    if (tb && !((uintptr_t)tb & 1) && cflags == cpu->tcg_cflags) {
        int slot = tb_jc_find(flags);

        if (likely(slot >= 0) && tb_link_try_valid(cpu, slot, id, pc)) {
            return tb->tc.ptr;
        }
    }

    if (check_for_breakpoints(cpu, pc, &cflags)) {
        cpu_loop_exit(cpu);
    }
    tb = tb_lookup(cpu, pc, cs_base, flags, cflags);
    if (tb == NULL) {
        return tcg_code_gen_epilogue;
    }

    if (likely(tb_page_addr1(tb) == -1 && cs_base == 0 &&
               cflags == cpu->tcg_cflags &&
               QTAILQ_EMPTY(&cpu->breakpoints) &&
               !qemu_loglevel_mask(CPU_LOG_TB_CPU | CPU_LOG_EXEC) &&
               tb_link_page_ok(id, tb_page_addr0(tb)))) {
        int slot = tb_jc_find(flags);

        if (!qatomic_read(&last->jmp_dest[n])) {
            tb_add_jump(last, n, tb);
        }
        /*
         * It can be linked to another block of the same page: that must be
         * the same address, so @tb has just been removed.
         */
        if (slot >= 0 && qatomic_read(&last->jmp_dest[n]) == (uintptr_t)tb) {
            tb_link_set_valid(cpu, slot, id, pc);
        }
    }
    return tb->tc.ptr;
}

/* Return the current PC from CPU, which may be cached in TB. */
static vaddr log_pc(""")])

sub("include/tcg/tcg.h", [("""/* Where a guest return continues if its address has been forgotten */
""", """const void *tb_link_miss(CPUArchState *env, uintptr_t last_n, uint32_t id);
/* Where a guest return continues if its address has been forgotten */
""")])
sub("include/tcg/tcg-opc.h", [("DEF(goto_pc, 0, 1, 2, TCG_OPF_BB_EXIT | TCG_OPF_BB_END)", "DEF(goto_pc, 0, 1, 2, TCG_OPF_BB_EXIT | TCG_OPF_BB_END)\nDEF(goto_page, 0, 0, 6, TCG_OPF_BB_EXIT | TCG_OPF_BB_END | TCG_OPF_NOT_PRESENT)")])
sub("include/tcg/tcg-op-common.h", [("""/* The same for a return; @slot is the one of tb_jc_slot(). */
""", """/*
 * tcg_gen_goto_page() - a direct jump to another page
 * @how: 0 or 1: the exit of the block; 2: 64-bit addresses; 4: a jump back
 * @id: from tb_link_new()
 * @pc_ofs: where the page is kept in env; its lower bits do not matter
 * @delta: the distance of the pages
 * @ofs: the position in the page
 */
void tcg_gen_goto_page(int how, uint32_t id, intptr_t jc_ofs, intptr_t pc_ofs,
                       int32_t delta, int ofs);
/* The same for a return; @slot is the one of tb_jc_slot(). */
""")])
sub("tcg/tcg-op.c", [("""void tcg_gen_return_to_pc(TCGv_i64 pc, intptr_t jc_ofs, int slot)
{
""", """void tcg_gen_goto_page(int how, uint32_t id, intptr_t jc_ofs, intptr_t pc_ofs,
                       int32_t delta, int ofs)
{
    plugin_gen_disable_mem_helpers();
#ifdef CONFIG_DEBUG_TCG
    tcg_debug_assert((tcg_ctx->goto_tb_issue_mask & (1 << (how & 1))) == 0);
    tcg_ctx->goto_tb_issue_mask |= 1 << (how & 1);
#endif
    tcg_gen_op6(INDEX_op_goto_page, 0, how, id, jc_ofs, pc_ofs,
                (TCGArg)(tcg_target_long)delta, ofs);
}

void tcg_gen_return_to_pc(TCGv_i64 pc, intptr_t jc_ofs, int slot)
{
""")])
sub("tcg/tcg.c", [
("""    case INDEX_op_goto_ptr:
    case INDEX_op_goto_pc:
    case INDEX_op_qemu_ld_i32:
""", """    case INDEX_op_goto_ptr:
    case INDEX_op_goto_pc:
    case INDEX_op_goto_page:
    case INDEX_op_qemu_ld_i32:
"""),
("""        case INDEX_op_goto_ptr:
    case INDEX_op_goto_pc:
            /* Unconditional branches; everything following is dead.  */
""", """        case INDEX_op_goto_ptr:
        case INDEX_op_goto_pc:
        case INDEX_op_goto_page:
            /* Unconditional branches; everything following is dead.  */
"""),
])
sub("tcg/optimize.c", [("""        case INDEX_op_goto_ptr:
        case INDEX_op_goto_pc:
""", """        case INDEX_op_goto_ptr:
        case INDEX_op_goto_pc:
        case INDEX_op_goto_page:
""")])

sub("tcg/i386/tcg-target.c.inc", [
("""static const tcg_insn_unit *tcg_ras_miss;
""", """static const tcg_insn_unit *tcg_ras_miss;
static const tcg_insn_unit *tcg_link_miss;
"""),
("""void tb_target_set_jmp_target(const TranslationBlock *tb, int n,
""", """static void tcg_out_goto_page(TCGContext *s, const TCGArg *args)
{
    uintptr_t tb = (uintptr_t)tcg_splitwx_to_rx((void *)s->gen_tb);
    int n = args[0] & 1, rexw = args[0] & 2 ? P_REXW : 0;
    uint32_t id = args[1];
    intptr_t jc_ofs = args[2], pc_ofs = args[3], delta = args[4];
    int ofs = args[5];
    TCGReg t = TCG_REG_EAX, epoch = TCG_REG_ECX;
    tcg_insn_unit *exit = NULL, *miss;

    if (args[0] & 4) {
        /* This can be part of a loop: see gen_tb_start() */
        tcg_out_modrm_offset(s, OPC_ARITH_EvIb, ARITH_CMP, TCG_AREG0,
                             NEG_OFS(icount_decr.u32));
        tcg_out8(s, 0);
        tcg_out_opc(s, OPC_JCC_long + JCC_JL, 0, 0, 0);
        exit = s->code_ptr;
        s->code_ptr += 4;
    }

    tcg_out_modrm_offset(s, OPC_ARITH_EvIz + rexw, ARITH_ADD, TCG_AREG0,
                         pc_ofs);
    tcg_out32(s, delta);
    tcg_out_ld(s, TCG_TYPE_PTR, t, TCG_AREG0, jc_ofs);
    tcg_out_ld(s, TCG_TYPE_I32, epoch, t, offsetof(CPUJumpCache, link_epoch));
    tcg_out_ld(s, TCG_TYPE_PTR, t, t,
               offsetof(CPUJumpCache, links[id >> TB_LINK_CHUNK_BITS]));
    tcg_out_modrm_offset(s, OPC_CMP_GvEv, epoch, t,
                         (id & ((1 << TB_LINK_CHUNK_BITS) - 1)) * 4);
    tcg_out_opc(s, OPC_JCC_long + JCC_JNE, 0, 0, 0);
    miss = s->code_ptr;
    s->code_ptr += 4;
    tcg_out_goto_tb(s, n);

    /* This is the cold section. */
    tcg_patch32(miss, s->code_ptr - miss - 4);
    tcg_out_modrm_offset(s, OPC_ARITH_EvIz + rexw, ARITH_AND, TCG_AREG0,
                         pc_ofs);
    tcg_out32(s, -(1 << TB_JC_PAGE_SHIFT));
    tcg_out_modrm_offset(s, OPC_ARITH_EvIz + rexw, ARITH_OR, TCG_AREG0,
                         pc_ofs);
    tcg_out32(s, ofs);
    tcg_out_movi(s, TCG_TYPE_PTR, TCG_REG_EDX, tb | n);
    tcg_out_movi(s, TCG_TYPE_I32, TCG_REG_R8, id);
    tcg_out_jmp(s, tcg_link_miss);

    if (exit) {
        tcg_patch32(exit, s->code_ptr - exit - 4);
        tcg_out_modrm_offset(s, OPC_ARITH_EvIz + rexw, ARITH_ADD, TCG_AREG0,
                             pc_ofs);
        tcg_out32(s, delta);
        tcg_out_modrm_offset(s, OPC_ARITH_EvIz + rexw, ARITH_AND, TCG_AREG0,
                             pc_ofs);
        tcg_out32(s, -(1 << TB_JC_PAGE_SHIFT));
        tcg_out_modrm_offset(s, OPC_ARITH_EvIz + rexw, ARITH_OR, TCG_AREG0,
                             pc_ofs);
        tcg_out32(s, ofs);
        tcg_out_jmp(s, tcg_code_gen_epilogue);
    }
    tcg_out_section(s, false);
}

void tb_target_set_jmp_target(const TranslationBlock *tb, int n,
"""),
("""    case INDEX_op_x86_ras_push:
        tcg_out_ras_push(s, a0, a1);
        break;
""", """    case INDEX_op_x86_ras_push:
        tcg_out_ras_push(s, a0, a1);
        break;
    case INDEX_op_goto_page:
        tcg_out_goto_page(s, args);
        break;
"""),
("""    tcg_out_ras_stubs(s);
    tcg_out_ldst_thunks(s);
}""", """    tcg_out_ras_stubs(s);

    /* RDX and R8 are the parameters of tb_link_miss(). */
    tcg_link_miss = tcg_splitwx_to_rx(s->code_ptr);
    tcg_out_pins(s, false, ALL_GENERAL_REGS);
    tcg_out_mov(s, TCG_TYPE_PTR, tcg_target_call_iarg_regs[1], TCG_REG_EDX);
    tcg_out_mov(s, TCG_TYPE_I32, tcg_target_call_iarg_regs[2], TCG_REG_R8);
    tcg_out_mov(s, TCG_TYPE_PTR, tcg_target_call_iarg_regs[0], TCG_AREG0);
    tcg_out_call_begin(s);
    tcg_out_branch(s, 1, (const tcg_insn_unit *)tb_link_miss);
    tcg_out_ld(s, TCG_TYPE_PTR, TCG_REG_ESP, TCG_AREG0, NEG_OFS(ras_sp));
    tcg_out_pins(s, true, tcg_target_call_clobber_regs);
    tcg_out_modrm(s, OPC_GRP5, EXT5_JMPN_Ev, TCG_REG_EAX);

    tcg_out_ldst_thunks(s);
}"""),
])

sub("target/i386/tcg/translate.c", [
("""    if (tb_cflags(s->base.tb) & CF_PCREL) {
        gen_pcrel_tl(s, cpu_eip, new_pc);
        /*
         * If we can prove the branch does not leave the page and we have
""", """#if defined(TARGET_X86_64) && !defined(CONFIG_USER_ONLY)
    /* To another page: this needs a check, see tb_link_miss(). */
    if (use_goto_tb && gen_eip_page_only(s) &&
        !translator_is_same_page(&s->base, new_pc)) {
        int64_t delta = (new_pc & TARGET_PAGE_MASK) -
                        (s->pc_save & TARGET_PAGE_MASK);
        int slot = gen_goto_eip_slot(s);
        uint32_t id = 0;

        if (slot >= 0 && delta == (int32_t)delta) {
            id = tb_link_new();
        }
        if (id) {
            bool back = CODE64(s) ? delta < 0
                                  : (uint32_t)new_pc < (uint32_t)s->pc_save;

            tcg_gen_goto_page(tb_num | CODE64(s) << 1 | back << 2, id,
                              (intptr_t)offsetof(X86CPU,
                                                 parent_obj.tb_jmp_cache[slot]) -
                              (intptr_t)offsetof(X86CPU, env),
                              offsetof(CPUX86State, eip), delta,
                              new_pc & ~TARGET_PAGE_MASK);
            s->base.is_jmp = DISAS_NORETURN;
            return;
        }
    }
#endif

    if (tb_cflags(s->base.tb) & CF_PCREL) {
        gen_pcrel_tl(s, cpu_eip, new_pc);
        /*
         * If we can prove the branch does not leave the page and we have
"""),
])
