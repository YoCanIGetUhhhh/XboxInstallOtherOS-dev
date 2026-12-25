/*
 * prof.c.inc - only for tests: what the virtual CPUs work on, looked at about 700 times per second
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * UWP_PROF=<file> switches it on.  Each virtual CPU that is busy is stopped for a moment; the place in the engine or the
 * block of the guest that runs, the program and the callers go to the file.  One of eight new blocks and the writes to pages
 * with code go there too, with the reason why the block had to be made.  prof_report.py turns the file into tables.
 */
#ifdef _WIN32
#include <windows.h>

typedef struct ProfRec {
    uint32_t ms;
    uint8_t cpu, in, kind, cpl;
    uint64_t addr;              /* place in the engine, in another library, or in the guest */
    uint64_t guest;             /* the block of the guest that called it, or the physical address */
    uint32_t caller[3];         /* places in the engine */
    uint32_t extra;
    char name[TASK_NAME];
} ProfRec;

enum { PROF_CODE = 1, PROF_ENGINE, PROF_OTHER, PROF_BLOCK, PROF_WRITE, PROF_MODULE, PROF_START, PROF_STEPS };
#define PROF_BUF    (1u << 20)
#define PROF_HIST   (1u << 21)

static ProfRec *prof_buf;
static uint32_t prof_n, prof_done;
static uint64_t *prof_hist;             /* what became of the last block at this physical address */
static uint32_t *prof_last;             /* its flags */
static FILE *prof_file;
static int64_t prof_t0;
static uintptr_t prof_text, prof_text_end;
static HMODULE prof_mods[64];
static int prof_nb_mods;

extern void (*uwp_prof_block)(CPUState *cs, TranslationBlock *tb, int from);
extern void (*uwp_prof_gone)(TranslationBlock *tb, int why);
extern void (*uwp_prof_write)(CPUState *cs, uint64_t phys, uintptr_t ra, int gone, bool empty);

static uint32_t prof_ms(void)
{
    return (get_clock() - prof_t0) / 1000000;
}

static ProfRec *prof_new(void)
{
    uint32_t i = qatomic_fetch_inc(&prof_n);
    ProfRec *r = &prof_buf[i % PROF_BUF];

    memset(r, 0, sizeof(*r));
    r->ms = prof_ms();
    return r;
}

static uint32_t prof_hash(uint64_t phys)
{
    return (phys * 0x9e3779b97f4a7c15ull) >> 43;
}

static void prof_name(CPUState *cs, char *name)
{
    vaddr task;

    name[0] = 0;
    if (cpu_task_known && !cpu_task_name(cs, &cpu_tasks[0], &task, name)) {
        name[0] = 0;
    }
}

/* A block has been made (0) or was found in the file with saved code (1). */
static void prof_block(CPUState *cs, TranslationBlock *tb, int from)
{
    uint64_t phys = tb_page_addr0(tb);
    uint32_t h = prof_hash(phys), fl = tb->flags * 31 + (uint32_t)tb->cs_base + tb->cflags * 7;
    uint64_t was = prof_hist[h];
    uint32_t why = 0, age = 0, last = prof_last[h];

    if ((was >> 16) == phys && was) {
        uint32_t now = prof_ms() >> 4;

        /* 2: something was written to the block, 3: thrown away to make room, 4: replaced by a better one */
        why = (was >> 12) & 15;
        age = (now - (was & 4095)) & 4095;      /* in steps of 16 ms, up to a minute */
        if (why == 1) {
            why = last == fl ? 6 : 7;           /* it is still there: with the same flags, with others */
        }
    }
    prof_hist[h] = phys << 16 | 1 << 12 | ((prof_ms() >> 4) & 4095);
    prof_last[h] = fl;
    if ((++cs->prof_blocks & 7) == 0) {
        ProfRec *r = prof_new();

        r->cpu = cs->cpu_index;
        r->in = from;
        r->cpl = tb->flags & HF_CPL_MASK;
        r->addr = tb->pc;
        r->guest = phys;
        r->caller[0] = why;
        r->caller[1] = age;
        r->caller[2] = tb->size;
        r->extra = tb->flags;
        prof_name(cs, r->name);
        qatomic_store_release(&r->kind, PROF_BLOCK);
    }
}

static void prof_gone(TranslationBlock *tb, int why)
{
    uint64_t phys = tb_page_addr0(tb);
    uint32_t h = prof_hash(phys);

    if ((prof_hist[h] >> 16) == phys) {
        prof_hist[h] = phys << 16 | why << 12 | ((prof_ms() >> 4) & 4095);
    }
}

static void prof_write(CPUState *cs, uint64_t phys, uintptr_t ra, int gone, bool empty)
{
    static __thread uint32_t n;

    if (gone || (++n & 15) == 0) {
        TranslationBlock *tb = ra ? tcg_tb_lookup(ra) : NULL;
        ProfRec *r = prof_new();

        r->cpu = cs ? cs->cpu_index : 99;
        r->cpl = tb ? tb->flags & HF_CPL_MASK : 9;
        r->addr = tb ? tb->pc : 0;
        r->guest = phys;
        r->extra = gone;
        r->caller[0] = empty;
        if (cs) {
            prof_name(cs, r->name);
        }
        qatomic_store_release(&r->kind, PROF_WRITE);
    }
}

static int prof_module(uintptr_t a, uint64_t *ofs)
{
    HMODULE m = NULL;
    char path[260] = "", *base;
    int i;

    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)a, &m)) {
        *ofs = a;
        return -1;
    }
    *ofs = a - (uintptr_t)m;
    for (i = 0; i < prof_nb_mods; i++) {
        if (prof_mods[i] == m) {
            return i;
        }
    }
    if (i < ARRAY_SIZE(prof_mods)) {
        ProfRec *r = prof_new();

        prof_mods[prof_nb_mods++] = m;
        GetModuleFileNameA(m, path, sizeof(path));
        base = strrchr(path, '\\');
        base = base ? base + 1 : path;
        r->extra = i;
        pstrcpy(r->name, sizeof(r->name), base);
        qatomic_store_release(&r->kind, PROF_MODULE);
    }
    return i;
}

/* Is there a call in front of this address of the engine? */
static bool prof_after_call(uintptr_t a)
{
    const uint8_t *p = (const uint8_t *)a;

    if (a < prof_text + 8 || a >= prof_text_end) {
        return false;
    }
    return p[-5] == 0xe8 || (p[-2] == 0xff && (p[-1] & 0x38) == 0x10) || (p[-3] == 0xff && (p[-2] & 0x38) == 0x10) ||
           (p[-6] == 0xff && (p[-5] & 0x38) == 0x10) || (p[-7] == 0xff && (p[-6] & 0x38) == 0x10) ||
           (p[-4] == 0xff && (p[-3] & 0x38) == 0x10);
}

typedef struct ProfThread {
    HANDLE h;
    DWORD tid;
    uintptr_t stack_end;
} ProfThread;

static void prof_look(ProfThread *t, DWORD tid, CPUState *cs, int who)
{
    static uintptr_t stack[192];
    static CONTEXT ctx __attribute__((aligned(16)));
    int in = cs ? qatomic_read(&cs->time_in) : CPU_TIME_OTHER, n = 0, found = 0;
    TranslationBlock *tb = NULL;
    ProfRec *r;
    uint64_t ofs;

    if (!tid || (cs && in == CPU_TIME_IDLE)) {
        return;
    }
    if (!t->h || t->tid != tid) {
        t->h = OpenThread(THREAD_GET_CONTEXT | THREAD_SUSPEND_RESUME | THREAD_QUERY_INFORMATION, FALSE, tid);
        t->tid = tid;
        t->stack_end = 0;
    }
    if (!t->h || SuspendThread(t->h) == (DWORD)-1) {
        return;
    }
    memset(&ctx, 0, sizeof(ctx));
    ctx.ContextFlags = CONTEXT_CONTROL;
    if (GetThreadContext(t->h, &ctx)) {
        if (!t->stack_end) {
            MEMORY_BASIC_INFORMATION m;

            if (VirtualQuery((void *)ctx.Rsp, &m, sizeof(m)) == sizeof(m)) {
                t->stack_end = (uintptr_t)m.BaseAddress + m.RegionSize;
            }
        }
        if (ctx.Rsp < t->stack_end) {
            n = MIN(ARRAY_SIZE(stack), (t->stack_end - ctx.Rsp) / 8);
            memcpy(stack, (void *)ctx.Rsp, n * 8);
        }
        if (cs) {
            in = qatomic_read(&cs->time_in);
        }
    }
    ResumeThread(t->h);
    if (!ctx.Rip || (cs && in == CPU_TIME_IDLE)) {
        return;
    }
    r = prof_new();
    r->cpu = who;
    r->in = in;
    r->extra = 0;
    if (in_code_gen_buffer((void *)ctx.Rip)) {
        tb = tcg_tb_lookup(ctx.Rip);
        r->kind = 0;
        r->addr = tb ? tb->pc : 0;
        r->extra = tb ? ctx.Rip - (uintptr_t)tb->tc.ptr : 0;
        ofs = PROF_CODE;
    } else {
        if (ctx.Rip >= prof_text && ctx.Rip < prof_text_end) {
            r->addr = ctx.Rip - (uintptr_t)__ImageBase;
            ofs = PROF_ENGINE;
        } else {
            uint64_t o;

            r->extra = prof_module(ctx.Rip, &o);
            r->addr = o;
            ofs = PROF_OTHER;
        }
        for (int i = 0; i < n && !tb; i++) {
            if (found < 3 && prof_after_call(stack[i])) {
                r->caller[found++] = stack[i] - (uintptr_t)__ImageBase;
            } else if (in_code_gen_buffer((void *)stack[i]) && (!cs || in == CPU_TIME_GUEST || in == CPU_TIME_PAGES || in == CPU_TIME_DEVICE)) {
                tb = tcg_tb_lookup(stack[i]);
            }
        }
        r->guest = tb ? tb->pc : 0;
    }
    r->cpl = tb ? tb->flags & HF_CPL_MASK : 9;
    if (cs) {
        prof_name(cs, r->name);
    }
    qatomic_store_release(&r->kind, ofs);
}

static void prof_flush(bool all)
{
    uint32_t end = qatomic_read(&prof_n) - (all ? 0 : 64);

    if ((int32_t)(end - prof_done) <= 0) {
        return;
    }
    if (end - prof_done > PROF_BUF) {
        prof_done = end - PROF_BUF;
    }
    while (prof_done != end) {
        uint32_t i = prof_done % PROF_BUF, n = MIN(end - prof_done, PROF_BUF - i);

        fwrite(&prof_buf[i], sizeof(ProfRec), n, prof_file);
        prof_done += n;
    }
    fflush(prof_file);
}

DWORD uwp_main_tid;

static void *prof_thread(void *opaque)
{
    static ProfThread cpus[16], others[2];
    unsigned steps = 0;
    uint32_t next = 1000;

    rcu_register_thread();
    while (!qatomic_read(&cpu_times_quit)) {
        CPUState *cs;

        Sleep(1);
        WITH_RCU_READ_LOCK_GUARD() {
            CPU_FOREACH(cs) {
                prof_look(&cpus[cs->cpu_index], cs->thread_id, cs, cs->cpu_index);
            }
        }
        steps++;
        if (prof_ms() >= next) {
            ProfRec *r = prof_new();

            r->extra = steps;
            qatomic_store_release(&r->kind, PROF_STEPS);
            steps = 0;
            next += 1000;
            prof_flush(false);
        }
    }
    (void)others;
    prof_flush(true);
    fclose(prof_file);
    rcu_unregister_thread();
    return NULL;
}

static QemuThread prof_qthread;

static void prof_start(void)
{
    const char *f = getenv("UWP_PROF");
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(__ImageBase + ((IMAGE_DOS_HEADER *)__ImageBase)->e_lfanew);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    ProfRec *r;

    if (!f || !*f) {
        return;
    }
    prof_file = fopen(f, "wb");
    if (!prof_file) {
        fprintf(stderr, "profile: cannot write %s\n", f);
        return;
    }
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if (!strncmp((char *)s[i].Name, ".text", 5)) {
            prof_text = (uintptr_t)__ImageBase + s[i].VirtualAddress;
            prof_text_end = prof_text + s[i].Misc.VirtualSize;
        }
    }
    prof_buf = g_new0(ProfRec, PROF_BUF);
    prof_hist = g_new0(uint64_t, PROF_HIST);
    prof_last = g_new0(uint32_t, PROF_HIST);
    prof_t0 = get_clock();
    r = prof_new();
    r->addr = g_get_real_time();
    qatomic_store_release(&r->kind, PROF_START);
    qatomic_set(&uwp_prof_write, prof_write);
    qatomic_set(&uwp_prof_gone, prof_gone);
    qatomic_set(&uwp_prof_block, prof_block);
    qemu_thread_create(&prof_qthread, "prof", prof_thread, NULL, QEMU_THREAD_JOINABLE);
    fprintf(stderr, "profile: %s, code of the engine %#llx + %#llx\n", f, (unsigned long long)(prof_text - (uintptr_t)__ImageBase),
            (unsigned long long)(prof_text_end - prof_text));
}

static void prof_stop(void)
{
    if (prof_file) {
        qatomic_set(&uwp_prof_block, NULL);
        qatomic_set(&uwp_prof_gone, NULL);
        qatomic_set(&uwp_prof_write, NULL);
        qemu_thread_join(&prof_qthread);
        prof_file = NULL;
    }
}
#else
static void prof_start(void)
{
}
static void prof_stop(void)
{
}
#endif
