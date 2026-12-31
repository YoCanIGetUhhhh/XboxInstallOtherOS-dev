#!/usr/bin/env python3
"""again.py <qemu-src> (after gather.py): code that comes back to memory is not translated again.

Blocks belong to a page of the guest's memory.  When Linux needs memory, it drops pages with code of programs (they are in
their files, after all), and reads them again later, to other pages.  The same happens when a program starts again.  Then
all of this code was translated again: a fifth of the work when programs are opened after a big game.

Now blocks whose page gets something else go to sleep in place of being thrown away, exactly as those that were loaded from the
file (see store.c.inc): before something is translated, a block that was made from the same bytes is looked for.

A block must not be used by anybody when it goes to sleep: a CPU can still be in it, or return to it.  So those that were
removed are collected, and the thread that empties old regions puts them to sleep, after each CPU has come out of generated code.
"""
import re
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("again.py: %s: expected 1 match, found %d for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("again: %s OK" % path)


sub("include/exec/translation-block.h", [("""#define TB_NO_CC_GUESS      0xff
    uint8_t cc_guess;
""", """#define TB_NO_CC_GUESS      0xff
    uint8_t cc_guess;
    /* It is in the index of blocks that can be used again; 2: it has gone to sleep, see tcg_store_rest() */
    uint8_t indexed;
""")])
sub("include/tcg/tcg.h", [("""void tcg_store_used(TranslationBlock *tb);
""", """void tcg_store_used(TranslationBlock *tb);
/* Blocks whose page has got something else, and that nobody uses any more; linked by jmp_list_next[0] */
void tcg_store_rest(TranslationBlock *tb);
extern unsigned tcg_store_again;
""")])

# ---- the index: always there, and for blocks of this run, too
s = open(ROOT + "tcg/store.c.inc").read()


def rep(old, new):
    global s
    if s.count(old) != 1:
        sys.exit("again.py: store.c.inc: expected 1 match, found %d for:\n%s" % (s.count(old), old))
    s = s.replace(old, new)


rep("""unsigned tcg_store_hits, tcg_store_misses;
""", """unsigned tcg_store_hits, tcg_store_misses, tcg_store_again;
""")
rep("""#define STORE_DELETED   1
""", """#define STORE_DELETED   1
#define STORE_NEAR      64                      /* see store_index_add() */
""")
rep("""    uint32_t mask;
    struct {
        uint32_t gen;                       /* of the data in the file */
""", """    uint32_t mask;
    uint32_t used;                          /* entries that are not free (deleted ones count) */
    bool running;                           /* the blocks are not from the file */
    struct {
        uint32_t gen;                       /* of the data in the file */
""")
rep("""    if (same >= STORE_SAME_MAX) {
        tb->store_state = TB_STORE_NONE;
        return;
    }
    /* An entry that has been deleted can be read at the same time. */
""", """    /*
     * Code that a program makes itself begins with the same few instructions again and again, so all of it has the same place in
     * the index, and hardly any of it comes back: whoever looks for a block must not have to go through thousands of them.
     */
    if (same >= STORE_SAME_MAX || (store.running && i - tb->key1 > STORE_NEAR)) {
        tb->store_state = TB_STORE_NONE;
        return;
    }
    store.used += !store.index[i & store.mask].ref;
    tb->indexed = 1;
    /* An entry that has been deleted can be read at the same time. */
""")
rep("""    if (rb->nb_loaded && store.index) {
        TranslationBlock *tb = rb->first;

        for (size_t i = 0; i < rb->nb_loaded; i++) {
            if (tb->key) {
                store_index_remove(tb);
            }
            tb = tb_from_ref(tb->next_ofs);
        }
    }
}
""", """    if (store.index) {
        for (TranslationBlock *tb = rb->first; tb; tb = tb_from_ref(tb->next_ofs)) {
            if (tb->indexed) {
                tb->indexed = 0;
                store_index_remove(tb);
            }
        }
    }
}

/* See native/tcg/again.py */
void tcg_store_rest(TranslationBlock *tb)
{
    TranslationBlock *next;

    qemu_mutex_lock(&store.lock);
    for (; tb; tb = next) {
        next = tb_from_ref(tb->jmp_list_next[0]);
        tb->jmp_list_next[0] = 0;
        if (!tb->indexed) {
            /* Lookups go on to the next free entry, so there have to be some. */
            if (!store.index || store.used > store.mask / 4 * 3) {
                continue;
            }
            tb->store_state = TB_STORE_NONE;
            store.running = true;
            store_index_add(tb);
            store.running = false;
            if (!tb->indexed) {
                continue;
            }
            tb->indexed = 2;
        }
        tb->page_nr[0] = tb->page_nr[1] = -1;
        tb->jc_cpus = 0;
        qatomic_set(&tb->cflags, tb->cflags & ~CF_INVALID);
        qatomic_store_release(&tb->store_state, TB_STORE_DORMANT);
    }
    qemu_mutex_unlock(&store.lock);
}
""")
rep("""        tb->store_state = tb->key ? TB_STORE_DORMANT : TB_STORE_NONE;
""", """        tb->store_state = tb->key ? TB_STORE_DORMANT : TB_STORE_NONE;
        tb->indexed = 0;
""")
rep("""        store.mask = MAX(pow2ceil(nb + nb / 2), 1024) - 1;
        store.index = g_new0(struct store_entry, store.mask + 1);
""", "")
rep("""    h->failures++;
    store_write_header();
    store.copy = g_malloc(region.stride + region.stride / 2);
    qemu_mutex_init(&store.lock);
""", """    /* Also for the blocks of this run which go to sleep */
    store.mask = MAX(pow2ceil(nb + nb / 2 + region.total_size / 2048), 1024) - 1;
    store.index = g_new0(struct store_entry, store.mask + 1);
    h->failures++;
    store_write_header();
    store.copy = g_malloc(region.stride + region.stride / 2);
    qemu_mutex_init(&store.lock);
""")
rep('''    fprintf(stderr, "translations: %u used from the file, %u new, %u directly\\n", qatomic_read(&tcg_store_hits),
            qatomic_read(&tcg_store_misses), qatomic_read(&tcg_direct_blocks));
''', '''    fprintf(stderr, "translations: %u used from the file, %u used again, %u new, %u directly\\n",
            qatomic_read(&tcg_store_hits) - qatomic_read(&tcg_store_again), qatomic_read(&tcg_store_again),
            qatomic_read(&tcg_store_misses), qatomic_read(&tcg_direct_blocks));
''')
open(ROOT + "tcg/store.c.inc", "w").write(s)
print("again: tcg/store.c.inc OK")

sub("accel/tcg/translate-all.c", [("""            tb->cs_base != cs_base || tb->key != walk.key ||
""", """            tb->cs_base != cs_base || tb->key != walk.key || tcg_region_renews(tb) ||
"""), ("""        tcg_store_used(tb);
        tcg_store_hits++;
""", """        tcg_store_used(tb);
        tcg_store_hits++;
        tcg_store_again += tb->indexed == 2;
"""), ("""    tb->store_state = TB_STORE_NONE;
    tb->key = 0;
""", """    tb->store_state = TB_STORE_NONE;
    tb->indexed = 0;
    tb->key = 0;
""")])

# ---- the blocks that were removed
s = open(ROOT + "accel/tcg/tb-maint.c").read()
rep_path = "tb-maint.c"


def rep2(old, new, count=1):
    global s
    if s.count(old) != count:
        sys.exit("again.py: tb-maint.c: expected %d, found %d for:\n%s" % (count, s.count(old), old))
    s = s.replace(old, new)


REST = '''/*
 * Blocks whose page has got something else: the newest one, the next ones by jmp_list_next[0], which they do not need any more.
 * See native/tcg/again.py
 */
static uint32_t tb_rest;

/* Called after the block was taken out of everything, and only for one that was still in there. */
static void tb_rest_add(TranslationBlock *tb)
{
    uint32_t old = qatomic_read(&tb_rest), seen;

    if (!tb->key || tb->superseded || !tcg_store_enabled || !qatomic_read(&tb_sweep_started) ||
        qatomic_read(&tb->store_state) != TB_STORE_ACTIVE) {
        return;
    }
    for (;;) {
        qatomic_set(&tb->jmp_list_next[0], old);
        seen = qatomic_cmpxchg(&tb_rest, old, tb_to_ref(tb, 0));
        if (seen == old) {
            break;
        }
        old = seen;
    }
}

/* This part of the buffer is about to be given out again. */
static void tb_rest_purge(uint32_t start, uint32_t end)
{
    uint32_t next;

    for (uint32_t ref = qatomic_xchg(&tb_rest, 0); ref; ref = next) {
        TranslationBlock *tb = tb_from_ref(ref);

        next = tb->jmp_list_next[0];
        if (ref < start || ref >= end) {
            tb_rest_add(tb);
        }
    }
}

'''
i = s.index("static bool tb_sweep_started;\n") + len("static bool tb_sweep_started;\n")
s = s[:i] + "\n" + REST + s[i:]

rep2("""    qht_reset_size(&tb_ctx.htable, CODE_GEN_HTABLE_SIZE);
    tb_remove_all();
    tb_link_reset_all();
""", """    qht_reset_size(&tb_ctx.htable, CODE_GEN_HTABLE_SIZE);
    tb_remove_all();
    tb_link_reset_all();
    qatomic_set(&tb_rest, 0);
""")
rep2("""    tb_wait_outside();
    for (int i = 0; i < n; i++) {
        tcg_region_free(nr[i]);
    }
""", """    tb_wait_outside();
    /* Those of other regions could stay, but that is not worth the work. */
    qatomic_set(&tb_rest, 0);
    for (int i = 0; i < n; i++) {
        tcg_region_free(nr[i]);
    }
""")
rep2("""    /* Whoever finds a block in the list of a page keeps the page locked. */
    tcg_region_free(r);
""", """    /* Whoever finds a block in the list of a page keeps the page locked. */
    tb_rest_purge(start, end);
    tcg_region_free(r);
""")
rep2("""unsigned tb_gathered;
int tb_gather_left;
""", """/* The blocks that were removed since the last time go to sleep: nobody is in them or returns to them any more. */
static void tb_rest_step(void)
{
    static int64_t next;
    unsigned flushes = qatomic_read(&tb_ctx.tb_flush_count), evicts = qatomic_read(&tb_ctx.tb_evict_count);
    int64_t now = get_clock();
    uint32_t ref;

    if (now < next || !qatomic_read(&tb_rest)) {
        return;
    }
    next = now + 100 * SCALE_MS;
    ref = qatomic_xchg(&tb_rest, 0);
    /* all return addresses */
    tb_sweep.start = tcg_splitwx_to_rx(tcg_tb_base);
    tb_sweep.size = SIZE_MAX / 2;
    tb_sweep_wait_for_all();
    tb_wait_outside();
    qemu_mutex_lock(&tb_sweep_lock);
    if (flushes == qatomic_read(&tb_ctx.tb_flush_count) && evicts == qatomic_read(&tb_ctx.tb_evict_count)) {
        tcg_store_rest(tb_from_ref(ref));
    }
    qemu_mutex_unlock(&tb_sweep_lock);
}

unsigned tb_gathered;
int tb_gather_left;
""")
rep2("""        if (gather) {
            more = tb_gather_step();
        }
""", """        if (gather) {
            more = tb_gather_step();
        }
        tb_rest_step();
""")
# do_tb_phys_invalidate(): true if this call has removed the block
i = s.index("static void do_tb_phys_invalidate(TranslationBlock *tb, bool rm_from_page_list)\n{")
j = s.index("\n}\n", i)
f = s[i:j]
f = f.replace("static void do_tb_phys_invalidate", "/* True: it was removed now, and not by somebody else before */\nstatic bool do_tb_phys_invalidate", 1)
if f.count("        return;\n") != 1:
    sys.exit("again.py: do_tb_phys_invalidate")
f = f.replace("        return;\n", "        return false;\n") + "\n    return true;"
s = s[:i] + f + s[j:]
rep2("""static void tb_phys_invalidate__locked(TranslationBlock *tb)
{
    qemu_thread_jit_write();
    do_tb_phys_invalidate(tb, true);
""", """static void tb_phys_invalidate__locked(TranslationBlock *tb)
{
    qemu_thread_jit_write();
    if (do_tb_phys_invalidate(tb, true)) {
        tb_rest_add(tb);
    }
""")
open(ROOT + "accel/tcg/tb-maint.c", "w").write(s)
print("again: accel/tcg/tb-maint.c OK")
