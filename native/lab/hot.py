#!/usr/bin/env python3
"""hot.py <qemu-src> (after store2.py): the blocks that run often are kept together, see hot.c.inc.
Each virtual CPU has two regions of the code buffer: one for them, and one for all others.
"""
import os
import shutil
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("hot.py: %s: expected 1 match, found %d for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("hot: %s OK" % path)


shutil.copy(os.path.join(os.path.dirname(os.path.abspath(__file__)), "hot.c.inc"), ROOT + "accel/tcg/hot.c.inc")
sub("include/tcg/tcg.h", [
("""    bool in_cold;
    uint8_t linked_goto_tb;
""", """    bool in_cold;
    uint8_t linked_goto_tb;
    /*
     * The region for blocks that run often, or the other one while such a
     * block is made: tcg_region_swap() exchanges it with the fields above.
     */
    struct tcg_region_spare {
        int region_nr;
        void *code_gen_buffer, *code_gen_ptr, *code_gen_highwater;
        size_t code_gen_buffer_size;
        void *cold_gen_ptr, *cold_gen_highwater;
    } spare;
    bool hot;
"""),
("""TranslationBlock *tcg_tb_alloc(TCGContext *s);
""", """TranslationBlock *tcg_tb_alloc(TCGContext *s);
/* See accel/tcg/hot.c.inc */
void tcg_region_swap(TCGContext *s);
bool tcg_region_is_hot(const void *p);
/* Blocks in the regions for those which run often, and the size of their code */
unsigned tcg_region_nb_hot(size_t *size);
"""),
])
sub("tcg/region.c", [
("""    void *cold_start, *cold_end;
    /* padding to avoid false sharing""", """    void *cold_start, *cold_end;
    bool hot;               /* for blocks that run often */
    /* padding to avoid false sharing"""),
("""        if (b->state == REGION_FREE && (!rb || b->hot_end)) {
""", """        if (b->hot_end && b->hot != s->hot) {
            continue;
        }
        if (b->state == REGION_FREE && (!rb || b->hot_end)) {
"""),
("""        rb->last_use = ++region.clock;
        qatomic_set(&rb->state, REGION_OPEN);
""", """        rb->last_use = ++region.clock;
        rb->hot = s->hot;
        qatomic_set(&rb->state, REGION_OPEN);
"""),
("""void tcg_region_initial_alloc(TCGContext *s)
{
    tcg_region_none(s);
}
""", """void tcg_region_initial_alloc(TCGContext *s)
{
    tcg_region_none(s);
    tcg_region_swap(s);
    tcg_region_none(s);
    s->hot = false;
}

/* The next block belongs to the other kind: @s->hot changes. */
void tcg_region_swap(TCGContext *s)
{
    struct tcg_region_spare t = s->spare;

    s->spare.region_nr = s->region_nr;
    s->spare.code_gen_buffer = s->code_gen_buffer;
    s->spare.code_gen_ptr = s->code_gen_ptr;
    s->spare.code_gen_highwater = s->code_gen_highwater;
    s->spare.code_gen_buffer_size = s->code_gen_buffer_size;
    s->spare.cold_gen_ptr = s->cold_gen_ptr;
    s->spare.cold_gen_highwater = s->cold_gen_highwater;
    s->region_nr = t.region_nr;
    s->code_gen_buffer = t.code_gen_buffer;
    s->code_gen_ptr = t.code_gen_ptr;
    s->code_gen_highwater = t.code_gen_highwater;
    s->code_gen_buffer_size = t.code_gen_buffer_size;
    s->cold_gen_ptr = t.cold_gen_ptr;
    s->cold_gen_highwater = t.cold_gen_highwater;
    s->hot = !s->hot;
}

bool tcg_region_is_hot(const void *p)
{
    return tc_ptr_to_region_blocks(p)->hot;
}

unsigned tcg_region_nb_hot(size_t *size)
{
    unsigned nb = 0;

    *size = 0;
    for (size_t r = 0; r < region.n; r++) {
        struct tcg_region_blocks *rb = region_blocks + r * blocks_size;

        if (rb->hot && rb->first) {
            nb += rb->nb;
            *size += (const char *)rb->last->tc.ptr + rb->last->tc.size - (const char *)rb->first->tc.ptr;
        }
    }
    return nb;
}
"""),
("""        tcg_region_none(qatomic_read(&tcg_ctxs[i]));
""", """        tcg_region_initial_alloc(qatomic_read(&tcg_ctxs[i]));
"""),
("""    ((struct tcg_region_blocks *)region_blocks)->hot_end = NULL;
    tcg_region_none(s);
""", """    ((struct tcg_region_blocks *)region_blocks)->hot_end = NULL;
    tcg_region_initial_alloc(s);
"""),
# Those which are full of blocks that run often are the last ones that go.
("""        if (b->state == REGION_FULL &&
            (!rb || (int32_t)(b->last_use - rb->last_use) < 0)) {
""", """        if (b->state == REGION_FULL &&
            (!rb || b->hot < rb->hot ||
             (b->hot == rb->hot && (int32_t)(b->last_use - rb->last_use) < 0))) {
"""),
])
sub("tcg/store.c.inc", [
("""    uint32_t valid;
};
""", """    uint32_t valid;
    uint32_t hot;                           /* see accel/tcg/hot.c.inc */
};
"""),
("""        *f = empty;
""", """        *f = empty;
        f->hot = rb->hot;
"""),
("""    rb->last_use = rank;

""", """    rb->last_use = rank;
    rb->hot = f->hot;

"""),
("""        /* Keep a quarter of the buffer for new blocks. */
        while (nb_regions > region.n / 4 * 3) {
            size_t worst = 0;

            for (size_t r = 1; r < region.n; r++) {
                if (h->regions[r].valid && (!h->regions[worst].valid ||
                                            h->regions[r].used < h->regions[worst].used)) {
                    worst = r;
                }
            }
""", """        /*
         * The regions for blocks that run often are only useful if there is not
         * much else in them.  They are made again then.
         */
        for (size_t r = 0; r < region.n; r++) {
            nb_hot += h->regions[r].valid && h->regions[r].hot;
        }
        for (size_t r = 0; r < region.n; r++) {
            struct store_region *f = &h->regions[r];

            if (f->valid && f->hot && (f->used < f->nb / 2 || nb_hot > region.n / 4)) {
                f->valid = 0;
                store.header_changed = true;
                nb_regions--;
            }
        }
        /* Keep a quarter of the buffer for new blocks. */
        while (nb_regions > region.n / 4 * 3) {
            size_t worst = 0;

            for (size_t r = 1; r < region.n; r++) {
                if (h->regions[r].valid &&
                    (!h->regions[worst].valid || h->regions[r].hot < h->regions[worst].hot ||
                     (h->regions[r].hot == h->regions[worst].hot &&
                      h->regions[r].used < h->regions[worst].used))) {
                    worst = r;
                }
            }
"""),
("""    size_t nb = 0, nb_regions = 0;
""", """    size_t nb = 0, nb_regions = 0, nb_hot = 0;
"""),
])
s = open(ROOT + "accel/tcg/translate-all.c").read()
a = """static TranslationBlock *tb_from_store(CPUState *cpu, vaddr pc, uint64_t cs_base,
"""
if s.count(a) != 1:
    sys.exit("hot.py: translate-all.c: tb_from_store")
s = s.replace(a, '#include "hot.c.inc"\n\n' + a)
open(ROOT + "accel/tcg/translate-all.c", "w").write(s)
sub("accel/tcg/translate-all.c", [
("""                                       const void *host_pc)
{
    uint32_t key1 = tb_store_key1(pc, cs_base, flags, cflags, host_pc);
    TCGStoreWalk walk;
""", """                                       const void *host_pc, bool hot)
{
    uint32_t key1 = tb_store_key1(pc, cs_base, flags, cflags, host_pc);
    TCGStoreWalk walk;
"""),
("""    if ((tb = best)) {
        if (qatomic_cmpxchg(""", """    if (best && hot && !tcg_region_is_hot(best->tc.ptr)) {
        /* It is translated again, for its better place. */
        return NULL;
    }
    if ((tb = best)) {
        if (qatomic_cmpxchg("""),
("""    bool may_store = false;

    assert_memory_lock();
""", """    bool may_store = false, hot;

    if (tcg_ctx->hot) {
        /* The last block was one of those. */
        tcg_region_swap(tcg_ctx);
    }
    assert_memory_lock();
"""),
("""        tb = tb_from_store(cpu, pc, cs_base, flags, cflags, phys_pc, host_pc);
        if (tb) {
            return tb;
        }
        tcg_store_misses++;
        may_store = true;
    }
""", """        hot = tb_is_hot(tb_store_key1(pc, cs_base, flags, cflags, host_pc));
        tb = tb_from_store(cpu, pc, cs_base, flags, cflags, phys_pc, host_pc, hot);
        if (tb) {
            return tb;
        }
        tcg_store_misses++;
        may_store = true;
        if (hot) {
            tcg_region_swap(tcg_ctx);
        }
    }
"""),
("""        tcg_store_start(id);
""", """        tcg_store_start(id);
        hot_start();
"""),
])
# prefer them
s = open(ROOT + "accel/tcg/translate-all.c").read()
a = """        if (score > best_score) {
            best = tb;
"""
if s.count(a) == 1:
    s = s.replace(a, """        if (tcg_region_is_hot(tb->tc.ptr)) {
            score += 32;
        }
""" + a)
else:
    sys.exit("hot.py: score")
open(ROOT + "accel/tcg/translate-all.c", "w").write(s)
