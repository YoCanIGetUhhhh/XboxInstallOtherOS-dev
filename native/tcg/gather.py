#!/usr/bin/env python3
"""gather.py <qemu-src> (after sweep.py): the code of a program that keeps a CPU busy is put together again.

Blocks lie in memory in the order in which they ran for the first time.  A game or a browser that has started needs only a
tenth of what it has translated until then (70 thousand of 1.5 million blocks of a desktop with Firefox), and this tenth is
spread between all the rest: each function of it is in other pages and in half empty lines of the caches.  In a test with
many functions this made a third of the speed.  Now, when hardly any new code comes for some seconds and a program works,
the thread of sweep.py cuts all ways to the old blocks, region by region.  Those that are looked for in the next seconds are
translated again, so they follow each other in new regions; all others stay where they are, for later.  As long as the program
works, the old regions are looked at once more each minute: a fight in a game needs other functions than a walk.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("gather.py: %s: expected 1 match, found %d for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("gather: %s OK" % path)


# ---------------------------------------------------------------------------------------------------------------------
# 1. Regions with a mark
# ---------------------------------------------------------------------------------------------------------------------
sub("include/tcg/tcg.h", [("""bool tcg_region_leaving(const void *p);
""", """bool tcg_region_leaving(const void *p);
/*
 * Blocks that are looked for in a marked region are translated again, see tb_gather_step().  tcg_region_renew() marks the
 * oldest full region that was given out at @clock or before, and returns -1 if there is none; tcg_region_quit() ends the use
 * of the region of this thread.
 */
uint32_t tcg_region_clock(void);
int tcg_region_renew(uint32_t clock);
void tcg_region_renew_end(void);
bool tcg_region_renews(const void *p);
/* More blocks of this marked region are wanted than could be made again now; tcg_region_next_more() finds such a region or -1. */
void tcg_region_more(const void *p);
int tcg_region_next_more(void);
void tcg_region_quit(TCGContext *s);
""")])
sub("tcg/region.c", [
("""    void *cold_start, *cold_end;
    /* padding to avoid false sharing is computed at run-time */
""", """    void *cold_start, *cold_end;
    bool renew;             /* see tcg_region_renew() */
    bool more;              /* see tcg_region_more() */
    bool quit;              /* see tcg_region_quit() */
    /* padding to avoid false sharing is computed at run-time */
"""),
("""bool tcg_region_alloc(TCGContext *s)
{
    struct tcg_region_blocks *rb = NULL;
    size_t r;
""", """uint32_t tcg_region_clock(void)
{
    return qatomic_read(&region.clock);
}

static bool region_renewing;

int tcg_region_renew(uint32_t clock)
{
    struct tcg_region_blocks *rb = NULL;
    int r = -1;

    qemu_mutex_lock(&region.lock);
    for (size_t i = 0; i < region.n; i++) {
        struct tcg_region_blocks *b = region_blocks + i * blocks_size;

        if (b->state == REGION_FULL && !b->renew && (int32_t)(b->last_use - clock) <= 0 &&
            (!rb || (int32_t)(b->last_use - rb->last_use) < 0)) {
            rb = b;
            r = i;
        }
    }
    if (rb) {
        qatomic_set(&rb->renew, true);
        qatomic_set(&region_renewing, true);
    }
    qemu_mutex_unlock(&region.lock);
    return r;
}

void tcg_region_renew_end(void)
{
    qemu_mutex_lock(&region.lock);
    qatomic_set(&region_renewing, false);
    for (size_t i = 0; i < region.n; i++) {
        struct tcg_region_blocks *b = region_blocks + i * blocks_size;

        qatomic_set(&b->renew, false);
        qatomic_set(&b->more, false);
    }
    qemu_mutex_unlock(&region.lock);
}

bool tcg_region_renews(const void *p)
{
    return unlikely(qatomic_read(&region_renewing)) && qatomic_read(&tc_ptr_to_region_blocks(p)->renew);
}

void tcg_region_more(const void *p)
{
    struct tcg_region_blocks *rb = tc_ptr_to_region_blocks(p);

    if (!qatomic_read(&rb->more)) {
        qatomic_set(&rb->more, true);
    }
}

int tcg_region_next_more(void)
{
    for (size_t i = 0; i < region.n; i++) {
        struct tcg_region_blocks *b = region_blocks + i * blocks_size;

        if (qatomic_read(&b->more)) {
            qatomic_set(&b->more, false);
            if (qatomic_read(&b->renew)) {
                return i;
            }
        }
    }
    return -1;
}

void tcg_region_quit(TCGContext *s)
{
    qemu_mutex_lock(&region.lock);
    if (s->region_nr >= 0) {
        struct tcg_region_blocks *rb = region_blocks + s->region_nr * blocks_size;

        rb->quit = true;    /* it has space left, see store_save_region() */
        tcg_region_close(s);
    }
    tcg_region_none(s);
    qemu_mutex_unlock(&region.lock);
}

bool tcg_region_alloc(TCGContext *s)
{
    struct tcg_region_blocks *rb = NULL;
    size_t r;
"""),
("""        rb->last_use = ++region.clock;
        qatomic_set(&rb->state, REGION_OPEN);
""", """        rb->last_use = ++region.clock;
        rb->quit = false;
        qatomic_set(&rb->state, REGION_OPEN);
"""),
])
# A region that was left before it was full is used again after the next start.  So its last block is not saved, as in one that is
# still in use: then the block before it leads to the place where the next one will be.
sub("tcg/store.c.inc", [("""        if (!n2 && state == REGION_OPEN) {
""", """        if (!n2 && (state == REGION_OPEN || rb->quit)) {
""")])

# ---------------------------------------------------------------------------------------------------------------------
# 2. A block that is looked for
# ---------------------------------------------------------------------------------------------------------------------
sub("accel/tcg/internal-common.h", [("""void tb_sweep_start(void);
""", """void tb_sweep_start(void);
/* Blocks that were translated again since the start of tb_gather_step(), and how many may be at the moment */
extern unsigned tb_gathered;
extern int tb_gather_left;
""")])
sub("accel/tcg/cpu-exec.c", [("""    return qht_lookup_custom(&tb_ctx.htable, &desc, h, tb_lookup_cmp);
}
""", """    tb = qht_lookup_custom(&tb_ctx.htable, &desc, h, tb_lookup_cmp);
    if (tb && unlikely(tcg_region_renews(tb))) {
        /* It is made again next to those that run before and after it, see tb_gather_step() */
        if (qatomic_read(&tb_gather_left) > 0 && qatomic_fetch_dec(&tb_gather_left) > 0) {
            tb_supersede(tb);
            qatomic_inc(&tb_gathered);
            return NULL;
        }
        tcg_region_more(tb);
    }
    return tb;
}
"""),
("""    tb_page_addr_t phys_pc;
    struct tb_desc desc;
    uint32_t h;

    desc.env = cpu_env(cpu);
""", """    tb_page_addr_t phys_pc;
    struct tb_desc desc;
    TranslationBlock *tb;
    uint32_t h;

    desc.env = cpu_env(cpu);
""")])

# ---------------------------------------------------------------------------------------------------------------------
# 3. The thread of sweep.py does it, one region at a time
# ---------------------------------------------------------------------------------------------------------------------
sub("accel/tcg/tb-jmp-cache.h", [("""void tb_jc_forget_area(const char *start, size_t size);
""", """void tb_jc_forget_area(const char *start, size_t size);
/* As @start: all regions that are marked, see tcg_region_renew() */
#define TB_JC_MARKED ((const char *)1)
""")])
sub("accel/tcg/tb-jmp-cache.c", [("""                    if (unlikely((size_t)(code - start) < size)) {
                        /* The vCPU can write""", """                    if (unlikely(start == TB_JC_MARKED ? code && in_code_gen_buffer(tcg_splitwx_to_rw(code)) &&
                                 tcg_region_renews(tcg_splitwx_to_rw(code)) : (size_t)(code - start) < size)) {
                        /* The vCPU can write""")])
sub("accel/tcg/tb-maint.c", [
("""static void *tb_sweep_thread(void *opaque)
{
    rcu_register_thread();
    for (;;) {
        int r;

        qemu_mutex_lock(&tb_sweep.lock);
        while (!tb_sweep.asked) {
            qemu_cond_wait(&tb_sweep.wake, &tb_sweep.lock);
        }
        tb_sweep.asked = false;
        qemu_mutex_unlock(&tb_sweep.lock);

        while (tcg_region_spare(NULL) < TCG_REGION_SPARE &&
""", """unsigned tb_gathered;
int tb_gather_left;

/* All ways to the blocks of this region are cut, but they can be used again.  @jc: also those in the jump caches */
static void tb_gather_region(int r, bool jc)
{
    unsigned flushes = qatomic_read(&tb_ctx.tb_flush_count);
    uint32_t start, end;
    TranslationBlock *tb;

    qemu_mutex_lock(&tb_sweep_lock);
    tb = tcg_region_first(r, &start, &end);
    /* It can have been emptied in the meantime, and given to somebody. */
    if (flushes == tb_ctx.tb_flush_count && tb && tcg_region_renews(tb)) {
        RCU_READ_LOCK_GUARD();
        if (jc) {
            tb_jc_forget_area(tcg_splitwx_to_rx(tcg_tb_base + start), end - start);
        }
        for (; tb; tb = tb_from_ref(tb->next_ofs)) {
            if (qatomic_read(&tb->jmp_list_head)) {
                tb_jmp_unlink(tb);
            }
        }
    }
    qemu_mutex_unlock(&tb_sweep_lock);
}

static void tb_gather_new_region(CPUState *cpu, run_on_cpu_data data)
{
    tcg_region_quit(tcg_ctx);
}

/*
 * Called ten times per second.  A program that works and has hardly any new
 * code for GATHER_CALM seconds has what it needs.  If GATHER_REGIONS regions
 * were filled since the last time, its blocks are spread over them: then the
 * blocks of all regions that run now are made again.  This is done slowly, so
 * that nobody notices it: at most GATHER_SHARE of them in each step (else the
 * whole code of a game would be missing at once, for a third of a second), and
 * a region of which more were wanted has its turn again.
 *
 * After that, the regions of that time are looked at again every minute,
 * all of them at once, because only few of their blocks still run.
 */
#define GATHER_CALM     6
#define GATHER_NEW      2500            /* new blocks per second */
#define GATHER_REGIONS  4
#define GATHER_TIME     3               /* seconds in which blocks are made again */
#define GATHER_SHARE    800             /* blocks in 50 ms */
#define GATHER_MOST     60              /* seconds */
static int tb_gather_again = 60;        /* seconds: UWP_GATHER */
static bool tb_gather_always;           /* for tests: UWP_GATHER=2 */

static bool tb_gather_step(void)
{
    static struct {
        enum { GATHER_NO, GATHER_CUT, GATHER_WAIT } state;
        bool again;
        int64_t next, begin, end;
        unsigned looks, busy, calm, regions, nr;
        uint32_t blocks, clock, until;
        int16_t region[256];
    } g;
    int64_t now = get_clock();
    uint32_t blocks = 0;
    CPUState *cpu;
    bool busy = false;
    int r;

    if (g.state != GATHER_NO) {
        qatomic_set(&tb_gather_left, GATHER_SHARE);
        if (now - g.begin < GATHER_MOST * NANOSECONDS_PER_SECOND && (r = tcg_region_next_more()) >= 0) {
            tb_gather_region(r, true);
            g.end = MAX(g.end, now + NANOSECONDS_PER_SECOND / 2);
            return true;
        }
    }
    switch (g.state) {
    case GATHER_CUT:
        if (g.again) {
            r = g.nr < g.regions ? g.region[g.nr++] : -1;
        } else {
            r = tcg_region_renew(g.until);
            g.regions += r >= 0;
        }
        if (r >= 0) {
            tb_gather_region(r, !g.again);
        } else {
            g.end = now + (tb_gather_always ? 0 : GATHER_TIME) * NANOSECONDS_PER_SECOND;
            g.state = GATHER_WAIT;
        }
        return true;
    case GATHER_WAIT:
        if (now > g.end) {
            unsigned n = qatomic_xchg(&tb_gathered, 0);

            tcg_region_renew_end();
            if (!g.again) {
                g.clock = tcg_region_clock();
            }
            g.state = GATHER_NO;
            g.calm = 0;
            if (!g.again || n > 1000) {
                info_report("code: %u blocks of %u %sregions run now and were put together, in %.1f s",
                            n, g.regions, g.again ? "old " : "", (now - g.begin) / 1e9);
            }
        }
        return true;
    default:
        break;
    }

    WITH_RCU_READ_LOCK_GUARD() {
        CPU_FOREACH(cpu) {
            busy |= qatomic_read(&cpu->time_in) == CPU_TIME_GUEST;
            blocks += qatomic_read(&cpu->time_blocks);
        }
    }
    g.looks++;
    g.busy += busy;
    if (now < g.next && !tb_gather_always) {
        return false;
    }
    g.calm = blocks - g.blocks < GATHER_NEW && g.busy * 10 >= g.looks * 7 ? g.calm + 1 : 0;
    g.blocks = blocks;
    g.looks = g.busy = 0;
    g.next = now + NANOSECONDS_PER_SECOND;
    if (g.calm < GATHER_CALM && !tb_gather_always) {
        return false;
    }
    if (tcg_region_clock() - g.clock >= GATHER_REGIONS || (tb_gather_always && !g.again)) {
        g.again = false;
        g.until = tcg_region_clock();
        WITH_RCU_READ_LOCK_GUARD() {
            CPU_FOREACH(cpu) {
                async_run_on_cpu(cpu, tb_gather_new_region, RUN_ON_CPU_NULL);
            }
        }
    } else if (g.end && (now - g.end >= tb_gather_again * NANOSECONDS_PER_SECOND || tb_gather_always)) {
        g.again = true;
    } else {
        return false;
    }
    g.begin = now;
    g.regions = g.nr = 0;
    if (g.again) {
        while (g.regions < ARRAY_SIZE(g.region) && (r = tcg_region_renew(g.until)) >= 0) {
            g.region[g.regions++] = r;
        }
        if (g.regions) {
            tb_jc_forget_area(TB_JC_MARKED, 0);
        }
    }
    g.state = GATHER_CUT;
    return true;
}

static void *tb_sweep_thread(void *opaque)
{
    const char *e = getenv("UWP_GATHER");
    bool gather = !(e && *e == '0'), more = false;

    if (e && atoi(e) > 0) {
        tb_gather_again = atoi(e);
        tb_gather_always = tb_gather_again == 2;
    }
    rcu_register_thread();
    for (;;) {
        int r;

        qemu_mutex_lock(&tb_sweep.lock);
        while (!tb_sweep.asked) {
            if (!gather) {
                qemu_cond_wait(&tb_sweep.wake, &tb_sweep.lock);
            } else if (!qemu_cond_timedwait(&tb_sweep.wake, &tb_sweep.lock, tb_gather_always ? 5 : more ? 50 : 100)) {
                break;
            }
        }
        tb_sweep.asked = false;
        qemu_mutex_unlock(&tb_sweep.lock);
        if (gather) {
            more = tb_gather_step();
        }

        while (tcg_region_spare(NULL) < TCG_REGION_SPARE &&
"""),
("""#include "qemu/main-loop.h"
""", """#include "qemu/main-loop.h"
#include "qemu/error-report.h"
"""),
# The new block for one that must not be looked for any more was thrown away, because there was one already: the old one.
# That was also the case when the flags at the start of a block were not those that it was made for (ccguess.py).
("""            a->range_checks == b->range_checks);
""", """            a->range_checks == b->range_checks &&
            a->superseded == b->superseded);
"""),
])
