/*
 * trace.c.inc - only for tests: which blocks run in each half second, for 1 of 8 blocks
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * UWP_TRACE=<file> switches it on.  Each block counts how often it runs (see trace.py).  trace_sim.py finds out from the file
 * how many blocks would have to be made again with other sizes of the code buffer, or with other rules for what is thrown away.
 */
typedef struct TraceBlock {
    uint32_t type, id, ms, size, key, flags;
    uint64_t phys, pc;
    char name[TASK_NAME];
} TraceBlock;

typedef struct TraceSeen {
    TranslationBlock *tb;
    uint32_t id, cnt;
} TraceSeen;

#define TRACE_MAX (4u << 20)

static FILE *trace_file;
static TraceSeen *trace_seen;
static uint32_t trace_nb;
static QemuMutex trace_lock;
static int64_t trace_t0;
static QemuThread trace_qthread;

extern void (*uwp_trace_block)(CPUState *cs, TranslationBlock *tb);

static uint32_t trace_key(TranslationBlock *tb)
{
    uint64_t phys = tb_page_addr0(tb), h = tb->flags * 0x9e3779b97f4a7c15ull ^ tb->size;
    const uint8_t *g;
    unsigned n;

    if (phys == -1) {
        return 1;
    }
    g = qemu_map_ram_ptr(NULL, phys);
    n = MIN(tb->size, (unsigned)-(int)(phys | TARGET_PAGE_MASK));
    for (unsigned i = 0; i < n; i += 8) {
        uint64_t w = 0;

        memcpy(&w, g + i, MIN(8, n - i));
        h = (h ^ w) * 0xff51afd7ed558ccdull;
        h ^= h >> 32;
    }
    return h;
}

static void trace_block(CPUState *cs, TranslationBlock *tb)
{
    uint32_t key = trace_key(tb), i;
    TraceBlock b;

    if (key & 7) {
        return;
    }
    memset(&b, 0, sizeof(b));
    b.type = 0x4b4c42;
    b.ms = (get_clock() - trace_t0) / 1000000;
    b.size = tb->tc.size + tb->search_offset + tb->icount * 13 / 4 + 8;
    b.key = key;
    b.flags = tb->flags ^ tb->cflags << 16 ^ tb->cs_base;
    b.phys = tb_page_addr0(tb);
    b.pc = tb->pc;
    if (cpu_task_known) {
        vaddr task;

        if (!cpu_task_name(cs, &cpu_tasks[0], &task, b.name)) {
            b.name[0] = 0;
        }
    }
    qemu_mutex_lock(&trace_lock);
    i = trace_nb;
    if (i < TRACE_MAX) {
        b.id = i;
        trace_seen[i] = (TraceSeen) { .tb = tb, .id = i, .cnt = 0 };
        fwrite(&b, sizeof(b), 1, trace_file);
        qatomic_store_release(&trace_nb, i + 1);
    }
    qemu_mutex_unlock(&trace_lock);
}

static void *trace_thread(void *opaque)
{
    uint32_t *ids = g_new(uint32_t, TRACE_MAX + 4);

    while (!qatomic_read(&cpu_times_quit)) {
        uint32_t n = 0, nb;

        g_usleep(500000);
        nb = qatomic_load_acquire(&trace_nb);
        for (uint32_t i = 0; i < nb; i++) {
            TraceSeen *t = &trace_seen[i];
            uint32_t c = qatomic_read(&t->tb->exec_cnt);

            if (c != t->cnt) {
                t->cnt = c;
                ids[3 + n++] = i;
            }
        }
        ids[0] = 0x43494c53;
        ids[1] = (get_clock() - trace_t0) / 1000000;
        ids[2] = n;
        qemu_mutex_lock(&trace_lock);
        fwrite(ids, 4, n + 3, trace_file);
        fflush(trace_file);
        qemu_mutex_unlock(&trace_lock);
    }
    fclose(trace_file);
    return NULL;
}

static void trace_start(void)
{
    const char *f = getenv("UWP_TRACE");
    int64_t head[2] = { 0x454341525455, 0 };

    if (!f || !*f || !(trace_file = fopen(f, "wb"))) {
        return;
    }
    qemu_mutex_init(&trace_lock);
    trace_seen = g_new0(TraceSeen, TRACE_MAX);
    trace_t0 = get_clock();
    head[1] = g_get_real_time();
    fwrite(head, 8, 2, trace_file);
    qatomic_set(&uwp_trace_block, trace_block);
    qemu_thread_create(&trace_qthread, "trace", trace_thread, NULL, QEMU_THREAD_JOINABLE);
    fprintf(stderr, "trace: %s\n", f);
}

static void trace_stop(void)
{
    if (trace_file) {
        qatomic_set(&uwp_trace_block, NULL);
        qemu_thread_join(&trace_qthread);
    }
}
