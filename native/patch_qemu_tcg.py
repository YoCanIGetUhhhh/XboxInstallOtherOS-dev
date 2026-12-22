"""CPU speed: look up the next translated block from inside the generated code (x86-64 guests, QEMU 10.0).

Every return, indirect call/jump and jump to another page ends in "find the translated block for this address".
QEMU calls a C helper for that each time. Browser-like code does this constantly (about 160 million times in a
14 s JavaScript test), so here the generated code checks the per-CPU jump cache itself and jumps straight on.
The helper is only called when the entry does not match.

An entry's direct pointer ("tc") is set only for ordinary 64-bit code (no breakpoints, no single-step, no logging)
and is cleared everywhere QEMU clears the jump cache. Setting it re-checks CF_INVALID afterwards, so a block thrown
away by another virtual CPU at the same moment cannot stay in the cache.
Run from the folder that contains qemu-src. Does nothing on other QEMU versions."""
import sys

root = sys.argv[1] if len(sys.argv) > 1 else "qemu-src/"
BITS = 13

if not open(root + "VERSION").read().strip().startswith("10.0."):
    print("TCG lookup patch: skipped (only for QEMU 10.0)")
    sys.exit(0)

def edit(path, pairs):
    s = open(root + path, encoding="utf-8").read()
    for old, new in pairs:
        if s.count(old) != 1:
            sys.exit("PATCH FAILED (%s): %d matches for: %s" % (path, s.count(old), old[:90]))
        s = s.replace(old, new)
    open(root + path, "w", encoding="utf-8", newline="\n").write(s)

edit("accel/tcg/tb-jmp-cache.h", [
    ("#define TB_JMP_CACHE_BITS 12\n", "#define TB_JMP_CACHE_BITS %d\n" % BITS),
    ("        TranslationBlock *tb;\n        vaddr pc;\n    } array[",
     "        TranslationBlock *tb;\n        vaddr pc;\n"
     "        const void *tc;      /* code to jump to directly from generated code, or NULL */\n"
     "        uint32_t flags;      /* tb->flags, valid when tc is set */\n"
     "        uint32_t unused;\n    } array["),
    ("} CPUJumpCache;\n",
     "} CPUJumpCache;\n\n#define TB_JMP_ENTRY_BITS 5\n"
     "QEMU_BUILD_BUG_ON(sizeof(((CPUJumpCache *)0)->array[0]) != (1 << TB_JMP_ENTRY_BITS));\n"),
])
edit("accel/tcg/translate-all.c", [
    ("        qatomic_set(&jc->array[i].tb, NULL);\n",
     "        qatomic_set(&jc->array[i].tb, NULL);\n        qatomic_set(&jc->array[i].tc, NULL);\n"),
])
edit("accel/tcg/cputlb.c", [
    ("        qatomic_set(&jc->array[i0 + i].tb, NULL);\n",
     "        qatomic_set(&jc->array[i0 + i].tb, NULL);\n        qatomic_set(&jc->array[i0 + i].tc, NULL);\n"),
])
edit("accel/tcg/tb-maint.c", [
    ("                qatomic_set(&jc->array[h].tb, NULL);\n",
     "                qatomic_set(&jc->array[h].tb, NULL);\n                qatomic_set(&jc->array[h].tc, NULL);\n"),
    # pairs with the barrier in jc_set_direct(): CF_INVALID must be visible before the entries are cleared
    ("static void tb_jmp_cache_inval_tb(TranslationBlock *tb)\n{\n    CPUState *cpu;\n",
     "static void tb_jmp_cache_inval_tb(TranslationBlock *tb)\n{\n    CPUState *cpu;\n\n    smp_mb();\n"),
])
edit("accel/tcg/cpu-exec.c", [
    ("    jc->array[hash].pc = pc;\n    qatomic_set(&jc->array[hash].tb, tb);\n\nhit:\n",
     "    qatomic_set(&jc->array[hash].tc, NULL);\n    jc->array[hash].pc = pc;\n"
     "    qatomic_set(&jc->array[hash].tb, tb);\n\nhit:\n"
     "    if (!qatomic_read(&jc->array[hash].tc)) {\n        jc_set_direct(cpu, jc, hash, tb);\n    }\n"),
])
s = open(root + "accel/tcg/cpu-exec.c", encoding="utf-8").read()
mark = "/**\n * tb_lookup:\n"
if s.count(mark) != 1:
    sys.exit("PATCH FAILED (cpu-exec.c): tb_lookup comment not found")
s = s.replace(mark, """/*
 * Let generated code jump to this entry directly (see gen_lookup_and_goto_ptr
 * in target/i386/tcg/translate.c), if it is plain 64-bit code and nothing
 * needs the checks in helper_lookup_tb_ptr().
 */
static inline void jc_set_direct(CPUState *cpu, CPUJumpCache *jc,
                                 uint32_t hash, TranslationBlock *tb)
{
#if defined(TARGET_X86_64) && !defined(CONFIG_USER_ONLY)
    if ((tb->flags & HF_CS64_MASK) &&
        tb_cflags(tb) == cpu->tcg_cflags &&
        curr_cflags(cpu) == cpu->tcg_cflags &&
        QTAILQ_EMPTY(&cpu->breakpoints) &&
        !qemu_loglevel_mask(CPU_LOG_TB_CPU | CPU_LOG_EXEC)) {
        jc->array[hash].flags = tb->flags;
        qatomic_set(&jc->array[hash].tc, tb->tc.ptr);
        /* Another CPU may have invalidated tb just now: pairs with
           the barrier in tb_jmp_cache_inval_tb(). */
        smp_mb();
        if (tb_cflags(tb) & CF_INVALID) {
            qatomic_set(&jc->array[hash].tc, NULL);
        }
    }
#endif
}

""" + mark)
old = "                jc = cpu->tb_jmp_cache;\n                jc->array[h].pc = pc;\n"
if s.count(old) != 1:
    sys.exit("PATCH FAILED (cpu-exec.c): main loop fill not found")
s = s.replace(old, "                jc = cpu->tb_jmp_cache;\n                qatomic_set(&jc->array[h].tc, NULL);\n                jc->array[h].pc = pc;\n")
open(root + "accel/tcg/cpu-exec.c", "w", encoding="utf-8", newline="\n").write(s)

edit("tcg/tcg-op.c", [
    ("void tcg_gen_lookup_and_goto_ptr(void)\n{\n",
     "void tcg_gen_goto_tc_ptr(TCGv_ptr ptr)\n{\n    plugin_gen_disable_mem_helpers();\n"
     "    tcg_gen_op1i(INDEX_op_goto_ptr, TCG_TYPE_PTR, tcgv_ptr_arg(ptr));\n}\n\n"
     "void tcg_gen_lookup_and_goto_ptr(void)\n{\n"),
])
edit("include/tcg/tcg-op-common.h", [
    ("void tcg_gen_lookup_and_goto_ptr(void);\n",
     "void tcg_gen_lookup_and_goto_ptr(void);\n/* Jump to translated code whose address is in ptr. */\nvoid tcg_gen_goto_tc_ptr(TCGv_ptr ptr);\n"),
])
edit("target/i386/tcg/system/bpt_helper.c", [
    ('#include "exec/helper-proto.h"\n', '#include "exec/helper-proto.h"\n#include "exec/tb-flush.h"\n'),
    ("                                        &env->cpu_breakpoint[index]);\n",
     "                                        &env->cpu_breakpoint[index]);\n"
     "            /* direct jumps skip the breakpoint check: remove them */\n"
     "            tcg_flush_jmp_cache(cs);\n"),
])
edit("target/i386/tcg/translate.c", [
    ('#include "exec/translator.h"\n', '#include "exec/translator.h"\n#include "tcg/tcg-temp-internal.h"\n#include "../../../accel/tcg/tb-hash.h"\n'),
    ("        tcg_gen_lookup_and_goto_ptr();\n", "        gen_lookup_and_goto_ptr(s);\n"),
    ("static void\ngen_eob(DisasContext *s, int mode)\n", """#define JC_ENV_OFF(field) \\
    ((intptr_t)offsetof(X86CPU, parent_obj.field) - (intptr_t)offsetof(X86CPU, env))
#define JC_ENTRY_OFF(field) offsetof(CPUJumpCache, array[0].field)

/*
 * Same as tcg_gen_lookup_and_goto_ptr(), but looks in the jump cache right
 * here instead of calling helper_lookup_tb_ptr(), which stays the slow path.
 */
static void gen_lookup_and_goto_ptr(DisasContext *s)
{
#if defined(TARGET_X86_64) && !defined(CONFIG_USER_ONLY)
    if (CODE64(s) && !(tb_cflags(s->base.tb) & CF_NO_GOTO_PTR)) {
        const int sh = TARGET_PAGE_BITS - TB_JMP_PAGE_BITS;
        TCGLabel *slow = gen_new_label();
        TCGv_i64 t = tcg_temp_ebb_new_i64();
        TCGv_i64 u = tcg_temp_ebb_new_i64();
        TCGv_i32 f = tcg_temp_ebb_new_i32();
        TCGv_i32 g = tcg_temp_ebb_new_i32();
        TCGv_ptr p = tcg_temp_ebb_new_ptr();
        TCGv_ptr q = tcg_temp_ebb_new_ptr();

        /* p = &jc->array[tb_jmp_cache_hash_func(eip)] */
        tcg_gen_shri_i64(t, cpu_eip, sh);
        tcg_gen_xor_i64(t, t, cpu_eip);
        tcg_gen_shri_i64(u, t, sh);
        tcg_gen_andi_i64(u, u, TB_JMP_PAGE_MASK);
        tcg_gen_andi_i64(t, t, TB_JMP_ADDR_MASK);
        tcg_gen_or_i64(t, t, u);
        tcg_gen_shli_i64(t, t, TB_JMP_ENTRY_BITS);
        tcg_gen_trunc_i64_ptr(q, t);
        tcg_gen_ld_ptr(p, tcg_env, JC_ENV_OFF(tb_jmp_cache));
        tcg_gen_add_ptr(p, p, q);

        tcg_gen_ld_i64(u, p, JC_ENTRY_OFF(pc));
        tcg_gen_brcond_i64(TCG_COND_NE, u, cpu_eip, slow);

        /* flags as in cpu_get_tb_cpu_state(); HF_CS64 in them means cs_base 0 */
        tcg_gen_ld_i32(f, tcg_env, offsetof(CPUX86State, eflags));
        tcg_gen_ld_i32(g, tcg_env, offsetof(CPUX86State, hflags));
        tcg_gen_andi_i32(f, f, IOPL_MASK | TF_MASK | RF_MASK | VM_MASK | AC_MASK);
        tcg_gen_or_i32(f, f, g);
        tcg_gen_ld_i32(g, p, JC_ENTRY_OFF(flags));
        tcg_gen_brcond_i32(TCG_COND_NE, f, g, slow);

        tcg_gen_ld_ptr(q, p, JC_ENTRY_OFF(tc));
        tcg_gen_brcondi_ptr(TCG_COND_EQ, q, 0, slow);

        /* see helper_lookup_tb_ptr() */
        tcg_gen_st8_i32(tcg_constant_i32(1), tcg_env, JC_ENV_OFF(neg.can_do_io));
        tcg_gen_goto_tc_ptr(q);

        gen_set_label(slow);
    }
#endif
    tcg_gen_lookup_and_goto_ptr();
}

static void
gen_eob(DisasContext *s, int mode)
"""),
])
print("QEMU TCG patch applied (block lookup in generated code, %d-entry jump cache)" % (1 << BITS))
