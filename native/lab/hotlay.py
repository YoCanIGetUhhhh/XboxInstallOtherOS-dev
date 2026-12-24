#!/usr/bin/env python3
"""hotlay.py <qemu-src> (after store2.py, ccguess.py): EXPERIMENT: blocks that run often are kept together.
UWP_HOT is a file with the keys of the blocks, sorted.
"""
import sys
ROOT = sys.argv[1].rstrip("/") + "/"
def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            raise SystemExit("hotlay: %s: %d x %r" % (path, n, old[:90]))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("hotlay:", path, "OK")

sub("include/tcg/tcg.h", [
("""    bool in_cold;
    uint8_t linked_goto_tb;
""", """    bool in_cold;
    uint8_t linked_goto_tb;
    /* For blocks that run often: exchanged with the fields above by tcg_region_swap() */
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
void tcg_region_swap(TCGContext *s);
bool tcg_region_hot(const void *p);
void tcg_hot_load(void);
bool tcg_hot_key(uint64_t key);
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
}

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

bool tcg_region_hot(const void *p)
{
    return tc_ptr_to_region_blocks(p)->hot;
}

static uint64_t *hot_keys;
static size_t nb_hot_keys;

void tcg_hot_load(void)
{
    const char *p = getenv("UWP_HOT");
    FILE *f = p && *p ? fopen(p, "rb") : NULL;

    if (f) {
        fseek(f, 0, SEEK_END);
        nb_hot_keys = ftell(f) / 8;
        rewind(f);
        hot_keys = g_new(uint64_t, nb_hot_keys + 1);
        nb_hot_keys = fread(hot_keys, 8, nb_hot_keys, f);
        fclose(f);
        fprintf(stderr, "hot: %zu keys\\n", nb_hot_keys);
    }
}

bool tcg_hot_key(uint64_t key)
{
    size_t a = 0, b = nb_hot_keys;

    while (a < b) {
        size_t m = (a + b) / 2;

        if (hot_keys[m] < key) {
            a = m + 1;
        } else {
            b = m;
        }
    }
    return a < nb_hot_keys && hot_keys[a] == key;
}
"""),
("""        tcg_region_none(qatomic_read(&tcg_ctxs[i]));
""", """        tcg_region_none(qatomic_read(&tcg_ctxs[i]));
        tcg_region_swap(qatomic_read(&tcg_ctxs[i]));
        tcg_region_none(qatomic_read(&tcg_ctxs[i]));
"""),
])
sub("tcg/store.c.inc", [
("""    uint32_t valid;
};
""", """    uint32_t valid;
    uint32_t hot;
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
])
sub("accel/tcg/translate-all.c", [
("""                                       const void *host_pc)
{
    uint32_t key1 = tb_store_key1(pc, cs_base, flags, cflags, host_pc);
    TCGStoreWalk walk;
""", """                                       const void *host_pc, bool *hot)
{
    uint32_t key1 = tb_store_key1(pc, cs_base, flags, cflags, host_pc);
    TCGStoreWalk walk;
"""),
("""        if (score > best_score) {
            best = tb;
""", """        if (tcg_region_hot(tb->tc.ptr)) {
            score += 32;
        }
        if (score > best_score) {
            best = tb;
"""),
("""    if ((tb = best)) {
        if (qatomic_cmpxchg(""", """    if (best && !tcg_region_hot(best->tc.ptr) && tcg_hot_key(best->key)) {
        *hot = true;
        return NULL;
    }
    if ((tb = best)) {
        if (qatomic_cmpxchg("""),
("""    bool may_store = false;

    assert_memory_lock();
""", """    bool may_store = false, hot = false;

    if (tcg_ctx->hot) {
        /* The last block was one of those. */
        tcg_region_swap(tcg_ctx);
    }
    assert_memory_lock();
"""),
("""flags, cflags, phys_pc, host_pc);
        if (tb) {
            return tb;
        }
        tcg_store_misses++;
        may_store = true;
    }
""", """flags, cflags, phys_pc, host_pc, &hot);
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
""", """        tcg_hot_load();
        tcg_store_start(id);
"""),
])
