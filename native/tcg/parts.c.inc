/*
 * parts.c.inc - in which parts of the busiest programs does the time go?  For the log
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * Each look of names.c.inc at a busy CPU also notes the page tables of the program and in which 64 KB it works (where its
 * last jump that is not fixed went, so calls of another library are always seen).  Once a minute the busiest threads get a
 * line: the files that are mapped at these places, or the name in the export table of a DLL (Wine copies some of them into
 * plain memory).  That tells whether a slow game waits for itself, for Direct3D, for OpenGL or for Linux.  The memory of the
 * guest is only read, see waits.c.inc.
 *
 * The two busiest threads of the minute before get two more lines: the places where they work most, and who had called
 * when they were in Linux (which function of Direct3D a game waits in).  Places in Linux are given from the start of the
 * system calls, because Linux moves itself to another address at each start; the first bytes of the code are there to find
 * the function again in another version of a file.
 */

#define PARTS_ROOM      4096        /* places, 64 KB each */
#define PARTS_MODULES   80
#define PARTS_SUMS      32

typedef struct CPUPart {
    uint64_t top;                   /* page tables, 0: free */
    uint64_t at;                    /* the first address that was seen in this place */
    uint64_t task;                  /* struct task_struct of the thread */
    unsigned n;
    int name;                       /* in cpu_task_names */
} CPUPart;

typedef struct CPUPartModule {
    uint64_t base, size;
    char name[40];
} CPUPartModule;

/* The same for exact places, and who called */
#define SPOTS_ROOM      8192
#define SPOTS_LINUX     1           /* in place of the page tables */
#define WATCHES         2
#define WATCH_CALLS     12

typedef struct CPUSpot {
    uint64_t top, at;
    unsigned n;
    int name;
} CPUSpot;

static CPUSpot cpu_spots[SPOTS_ROOM];
static uint64_t cpu_spots_base;     /* the start of the system calls */
static struct {
    int name;                       /* in cpu_task_names + 1, 0: nobody */
    unsigned looks;
    int64_t last;
    struct {
        char text[420];
        unsigned n;
    } calls[WATCH_CALLS];
} cpu_watch[WATCHES];
static uint64_t cpu_watch_top;      /* the program that is open in cpu_parts_waits */
static int64_t cpu_watch_open;

static CPUPart cpu_parts[PARTS_ROOM];
static unsigned cpu_parts_linux[TASK_NAMES], cpu_parts_lost[TASK_NAMES];
static Waits *cpu_parts_waits;      /* where the fields of the kernel are */
static bool cpu_parts_files;        /* they are known */

static void cpu_spot_add(int name, uint64_t top, uint64_t at)
{
    unsigned h = ((top >> 12) * 31 + (at >> 2) * 0x9e3779b1u + name * 7) % SPOTS_ROOM;

    for (int i = 0; i < 16; i++, h = (h + 1) % SPOTS_ROOM) {
        CPUSpot *p = &cpu_spots[h];

        if (!p->n) {
            *p = (CPUSpot) { .top = top, .at = at, .name = name };
        }
        if (p->top == top && p->at == at && p->name == name) {
            p->n++;
            return;
        }
    }
}

/* A busy thread is in Linux just now: who has called? */
static void cpu_watch_look(int k, int name, vaddr task, uint64_t top)
{
    Waits *w = cpu_parts_waits;
    int64_t now = get_clock();
    char what[80], s[1000], text[420], *from;
    int least = 0, commas = 0;

    if (now - cpu_watch[k].last < 1200 * SCALE_MS || !w || !cpu_parts_files) {
        return;
    }
    cpu_watch[k].last = now;
    if (cpu_watch_top != top || now - cpu_watch_open > 20 * NANOSECONDS_PER_SECOND) {
        waits_open(w, waits_kernel(w, task + w->mm, 8));
        cpu_watch_top = top;
        cpu_watch_open = now;
    }
    if (!waits_calls(w, task, cpu_task_names[name].name, what, sizeof(what), s, sizeof(s))) {
        return;
    }
    /* The Windows side says more, if there is one */
    from = strstr(s, " | ");
    from = from ? from + 3 : s;
    for (char *c = from; *c; c++) {
        if (*c == '<' && ++commas == 7) {
            *c = 0;
            break;
        }
    }
    snprintf(text, sizeof(text), "%s: %s", what, from);
    cpu_watch[k].looks++;
    for (int i = 0; i < WATCH_CALLS; i++) {
        if (!strcmp(cpu_watch[k].calls[i].text, text)) {
            cpu_watch[k].calls[i].n++;
            return;
        }
        least = cpu_watch[k].calls[i].n < cpu_watch[k].calls[least].n ? i : least;
    }
    pstrcpy(cpu_watch[k].calls[least].text, sizeof(text), text);
    cpu_watch[k].calls[least].n = 1;
}

/* This CPU works for this program.  Called with the RCU lock. */
static void cpu_part_add(CPUState *cs, int name, vaddr task)
{
    CPUX86State *env = cpu_env(cs);
    uint64_t top = env->cr[3] & 0x000ffffffffff000ull, at = env->eip;
    unsigned h;

    if (!(env->hflags & HF_CPL_MASK)) {
        cpu_parts_linux[name]++;
#ifdef TARGET_X86_64
        cpu_spots_base = env->lstar;
#endif
        cpu_spot_add(name, SPOTS_LINUX, at);
        for (int k = 0; k < WATCHES; k++) {
            if (cpu_watch[k].name == name + 1) {
                cpu_watch_look(k, name, task, top);
            }
        }
        return;
    }
    if (!(env->hflags & HF_CS64_MASK)) {
        at = (uint32_t)(at + env->segs[R_CS].base);
    }
    cpu_spot_add(name, top, at);
    h = ((top >> 12) * 31 + (at >> 16) * 0x9e3779b1u + name * 7) % PARTS_ROOM;
    for (int i = 0; i < 16; i++, h = (h + 1) % PARTS_ROOM) {
        CPUPart *p = &cpu_parts[h];

        if (!p->top) {
            *p = (CPUPart) { .top = top, .at = at, .task = task, .n = 1, .name = name };
            return;
        }
        if (p->top == top && p->at >> 16 == at >> 16 && p->name == name) {
            p->n++;
            return;
        }
    }
    cpu_parts_lost[name]++;
}

/* A DLL of Windows that has this address in it */
static bool cpu_part_dll(Waits *w, uint64_t addr, CPUPartModule *m)
{
    uint64_t base = addr & ~0xffffull;

    for (int i = 0; i < 2048 && base; i++, base -= 0x10000) {
        uint16_t mz;
        uint32_t pe, h[64], dir[4];

        if (!waits_user(w, base, &mz, 2) || mz != 0x5a4d || !waits_user(w, base + 0x3c, &pe, 4) || pe > 4096 ||
            !waits_user(w, base + pe, h, sizeof(h)) || h[0] != 0x4550) {
            continue;
        }
        if (addr - base >= h[20]) {     /* SizeOfImage */
            return false;
        }
        m->base = base;
        m->size = h[20];
        pe = (h[6] & 0xffff) == 0x20b ? h[34] : h[30];
        if (!pe || pe >= m->size || !waits_user(w, base + pe, dir, sizeof(dir)) || dir[3] >= m->size ||
            !waits_user(w, base + dir[3], m->name, sizeof(m->name) - 1)) {
            pstrcpy(m->name, sizeof(m->name), "the program itself");
        }
        return true;
    }
    return false;
}

/* The file that is mapped at this address */
static bool cpu_part_file(Waits *w, uint64_t addr, CPUPartModule *m)
{
    const WaitsVma *v = w->nr_vma ? waits_vma(w, addr) : NULL;

    if (v && !v->file && v->flags & 4 && v->end - v->start <= 0x4000) {
        pstrcpy(m->name, sizeof(m->name), "calls of Linux");        /* the "vdso" */
    } else if (!v || !v->file || !waits_file(w, v->file, m->name, sizeof(m->name))) {
        return false;
    }
    m->base = v->start;
    m->size = v->end - v->start;
    return true;
}

static void cpu_part_line(Waits *w, int name)
{
    CPUPartModule *mod = g_new0(CPUPartModule, PARTS_MODULES);
    struct {
        char name[40];
        unsigned n;
    } sum[PARTS_SUMS] = { { "Linux", cpu_parts_linux[name] } };
    unsigned all = cpu_parts_linux[name] + cpu_parts_lost[name];
    int nr = 1, nr_mod = 0, searches = 0, pos = 0;
    uint64_t top = 0;
    char s[500];

    for (;;) {
        /* one program after the other: a name can belong to several */
        uint64_t next = 0, task = 0;

        for (int i = 0; i < PARTS_ROOM; i++) {
            if (cpu_parts[i].name == name && cpu_parts[i].top > top && (!next || cpu_parts[i].top < next)) {
                next = cpu_parts[i].top;
                task = cpu_parts[i].task;
            }
        }
        if (!next) {
            break;
        }
        top = next;
        nr_mod = 0;
        w->nr_vma = 0;
        if (cpu_parts_files) {
            waits_open(w, waits_kernel(w, task + w->mm, 8));
            if ((w->top ^ top) & ~0x1fffull) {
                w->nr_vma = 0;      /* it has ended, and something else is there now */
            }
        }
        w->top = top;
        for (int i = 0; i < PARTS_ROOM; i++) {
            const CPUPart *p = &cpu_parts[i];
            uint64_t addr = p->at;
            const char *is = "other";
            int k = 0;

            if (p->top != top || p->name != name) {
                continue;
            }
            all += p->n;
            while (k < nr_mod && addr - mod[k].base >= mod[k].size) {
                k++;
            }
            if (k == nr_mod && nr_mod < PARTS_MODULES && searches < 200) {
                CPUPartModule *m = &mod[k];

                memset(m, 0, sizeof(*m));
                searches++;
                if (cpu_part_file(w, addr, m) || cpu_part_dll(w, addr, m)) {
                    waits_clean(m->name);
                    nr_mod++;
                }
            }
            if (k < nr_mod) {
                is = mod[k].name;
            }
            k = 0;
            while (k < nr && strcmp(sum[k].name, is)) {
                k++;
            }
            if (k == PARTS_SUMS) {
                k--;
            } else if (k == nr) {
                pstrcpy(sum[k].name, sizeof(sum[k].name), is);
                nr++;
            }
            sum[k].n += p->n;
        }
    }
    for (int k = 0; k < 9 && all && pos < sizeof(s) - 60; k++) {
        int best = 0;

        for (int i = 1; i < nr; i++) {
            best = sum[i].n > sum[best].n ? i : best;
        }
        if (sum[best].n * 100 < all) {
            break;
        }
        pos += snprintf(s + pos, sizeof(s) - pos, "%s %s %u%%", k ? "," : "", sum[best].name, (100 * sum[best].n + all / 2) / all);
        sum[best].n = 0;
    }
    if (pos) {
        fprintf(stderr, "time, inside %s:%s\n", cpu_task_names[name].name, s);
        fflush(stderr);
    }
    g_free(mod);
}

/* The places where a thread works most, and who had called when it was in Linux */
static void cpu_spot_line(Waits *w, int name)
{
    unsigned all = 0;
    char s[1400];
    int pos = 0;

    for (int i = 0; i < SPOTS_ROOM; i++) {
        all += cpu_spots[i].n && cpu_spots[i].name == name ? cpu_spots[i].n : 0;
    }
    for (int k = 0; k < 12 && all && pos < sizeof(s) - 200; k++) {
        CPUSpot *p = NULL;
        char place[110];
        uint8_t code[12] = { 0 };

        for (int i = 0; i < SPOTS_ROOM; i++) {
            if (cpu_spots[i].name == name && cpu_spots[i].n && (!p || cpu_spots[i].n > p->n)) {
                p = &cpu_spots[i];
            }
        }
        if (!p || p->n * 50 < all) {
            break;
        }
        if (p->top == SPOTS_LINUX) {
            int64_t d = p->at - cpu_spots_base;

            snprintf(place, sizeof(place), "Linux%c%" PRIx64, d < 0 ? '-' : '+', (uint64_t)(d < 0 ? -d : d));
            cpu_task_read(w->cs, p->at, code, sizeof(code));
        } else {
            if (w->top != p->top) {
                /* the program is open if cpu_part_line() has found one only */
                snprintf(place, sizeof(place), "%" PRIx64, p->at);
            } else {
                waits_place(w, p->at, place, sizeof(place), cpu_task_names[name].name);
                waits_user(w, p->at, code, sizeof(code));
            }
        }
        waits_clean(place);
        pos += snprintf(s + pos, sizeof(s) - pos, "%s %s %u%% (", k ? "," : "", place, (100 * p->n + all / 2) / all);
        for (int i = 0; i < sizeof(code); i++) {
            pos += snprintf(s + pos, sizeof(s) - pos, "%02x", code[i]);
        }
        pos += snprintf(s + pos, sizeof(s) - pos, ")");
        p->n = 0;
    }
    if (pos) {
        fprintf(stderr, "time, places in %s:%s\n", cpu_task_names[name].name, s);
    }
    for (int k = 0; k < WATCHES; k++) {
        if (cpu_watch[k].name != name + 1 || !cpu_watch[k].looks) {
            continue;
        }
        for (int m = 0; m < 4; m++) {
            int best = 0;

            for (int i = 1; i < WATCH_CALLS; i++) {
                best = cpu_watch[k].calls[i].n > cpu_watch[k].calls[best].n ? i : best;
            }
            if (!cpu_watch[k].calls[best].n || (m && cpu_watch[k].calls[best].n < 2)) {
                break;
            }
            waits_clean(cpu_watch[k].calls[best].text);
            fprintf(stderr, "time, %s in Linux, %u of %u times for %s\n", cpu_task_names[name].name, cpu_watch[k].calls[best].n,
                    cpu_watch[k].looks, cpu_watch[k].calls[best].text);
            cpu_watch[k].calls[best].n = 0;
        }
    }
    fflush(stderr);
}

/* The threads that keep a CPU busy for more than a third of the time, at most three.  Before cpu_task_line(). */
static void cpu_part_lines(unsigned steps)
{
    int watch[WATCHES] = { 0 };

    Waits *w = cpu_parts_waits;
    bool done[TASK_NAMES] = { false };

    rcu_read_lock();
    for (int k = 0; k < 3 && steps; k++) {
        int best = -1;

        for (int i = 0; i < TASK_NAMES; i++) {
            if (!done[i] && cpu_task_names[i].n * 100ull >= 33ull * steps && strncmp(cpu_task_names[i].name, "swapper/", 8) &&
                (best < 0 || cpu_task_names[i].n > cpu_task_names[best].n)) {
                best = i;
            }
        }
        if (best < 0) {
            break;
        }
        done[best] = true;
        if (!w) {
            w = cpu_parts_waits = g_new0(Waits, 1);
            w->cs = first_cpu;
            w->vma = g_new(WaitsVma, WAITS_VMAS);
            cpu_parts_files = waits_prepare(w);
        }
        cpu_part_line(w, best);
        cpu_watch_top = 0;
        if (k < WATCHES) {
            cpu_spot_line(w, best);
            watch[k] = best + 1;
        }
    }
    rcu_read_unlock();
    memset(cpu_watch, 0, sizeof(cpu_watch));
    for (int k = 0; k < WATCHES; k++) {
        cpu_watch[k].name = watch[k];
    }
    memset(cpu_spots, 0, sizeof(cpu_spots));
    memset(cpu_parts, 0, sizeof(cpu_parts));
    memset(cpu_parts_linux, 0, sizeof(cpu_parts_linux));
    memset(cpu_parts_lost, 0, sizeof(cpu_parts_lost));
}
