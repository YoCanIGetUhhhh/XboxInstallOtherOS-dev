/*
 * parts.c.inc - in which parts of the busiest programs does the time go?  For the log
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * Each look of names.c.inc at a busy CPU also notes the page tables of the program and in which 64 KB it works (where its
 * last jump that is not fixed went, so calls of another library are always seen).  Once a minute the busiest threads get a
 * line: the libraries of these places, with their own names (the export table of a DLL, DT_SONAME of a library of Linux).
 * That tells whether a slow game waits for itself, for Direct3D, for OpenGL or for Linux.  The memory of the guest is only
 * read.
 */

#define PARTS_ROOM      4096        /* places */
#define PARTS_MODULES   64
#define PARTS_SUMS      32

typedef struct CPUPart {
    uint64_t top;                   /* page tables, 0: free */
    uint64_t place;
    unsigned n;
    int name;                       /* in cpu_task_names */
} CPUPart;

typedef struct CPUPartModule {
    uint64_t base, size;
    char name[40];
} CPUPartModule;

static CPUPart cpu_parts[PARTS_ROOM];
static unsigned cpu_parts_linux[TASK_NAMES], cpu_parts_lost[TASK_NAMES];

/* This CPU works for this program.  Called with the RCU lock. */
static void cpu_part_add(CPUState *cs, int name)
{
    CPUX86State *env = cpu_env(cs);
    uint64_t top = env->cr[3] & 0x000ffffffffff000ull, place = env->eip >> 16;
    unsigned h;

    if (!(env->hflags & HF_CPL_MASK)) {
        cpu_parts_linux[name]++;
        return;
    }
    if (!(env->hflags & HF_CS64_MASK)) {
        place = (uint32_t)(env->eip + env->segs[R_CS].base) >> 16;
    }
    h = ((top >> 12) * 31 + place * 0x9e3779b1u + name * 7) % PARTS_ROOM;
    for (int i = 0; i < 16; i++, h = (h + 1) % PARTS_ROOM) {
        CPUPart *p = &cpu_parts[h];

        if (!p->top) {
            *p = (CPUPart) { .top = top, .place = place, .n = 1, .name = name };
            return;
        }
        if (p->top == top && p->place == place && p->name == name) {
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

/* The same for a library of Linux */
static bool cpu_part_so(Waits *w, uint64_t addr, CPUPartModule *m)
{
    uint64_t base = addr & ~0xfffull;

    for (int i = 0; i < 65536 && base; i++, base -= 0x1000) {
        uint8_t h[64], ph[56];
        uint32_t magic;
        uint64_t end = 0, dyn = 0, dyn_len = 0, name = 0, strs = 0;
        bool wide;
        int n;

        if (!waits_user(w, base, &magic, 4) || magic != 0x464c457f || !waits_user(w, base, h, sizeof(h)) || h[4] < 1 || h[4] > 2) {
            continue;
        }
        wide = h[4] == 2;
        n = lduw_le_p(h + (wide ? 56 : 44));
        for (int k = 0; k < n && k < 24; k++) {
            uint64_t at = base + (wide ? ldq_le_p(h + 32) + 56 * k : ldl_le_p(h + 28) + 32 * k), from, len;

            if (!waits_user(w, at, ph, wide ? 56 : 32)) {
                break;
            }
            from = wide ? ldq_le_p(ph + 16) : ldl_le_p(ph + 8);
            len = wide ? ldq_le_p(ph + 40) : ldl_le_p(ph + 20);
            if (ldl_le_p(ph) == 1) {            /* PT_LOAD */
                end = MAX(end, from + len);
            } else if (ldl_le_p(ph) == 2) {     /* PT_DYNAMIC */
                dyn = from;
                dyn_len = len;
            }
        }
        if (addr - base >= end) {
            return false;
        }
        m->base = base;
        m->size = end;
        for (uint64_t k = 0; k < MIN(dyn_len, 4096); k += wide ? 16 : 8) {
            uint64_t tag, v;

            if (!waits_user(w, base + dyn + k, ph, wide ? 16 : 8)) {
                break;
            }
            tag = wide ? ldq_le_p(ph) : ldl_le_p(ph);
            v = wide ? ldq_le_p(ph + 8) : ldl_le_p(ph + 4);
            if (!tag) {
                break;
            }
            name = tag == 14 ? v : name;
            strs = tag == 5 ? v : strs;
        }
        if (!name || !strs || !waits_user(w, (strs < base ? base + strs : strs) + name, m->name, sizeof(m->name) - 1)) {
            pstrcpy(m->name, sizeof(m->name), "the program itself");
        }
        return true;
    }
    return false;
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
        uint64_t next = 0;

        for (int i = 0; i < PARTS_ROOM; i++) {
            if (cpu_parts[i].name == name && cpu_parts[i].top > top && (!next || cpu_parts[i].top < next)) {
                next = cpu_parts[i].top;
            }
        }
        if (!next) {
            break;
        }
        top = w->top = next;
        nr_mod = 0;
        for (int i = 0; i < PARTS_ROOM; i++) {
            const CPUPart *p = &cpu_parts[i];
            uint64_t addr = p->place << 16;
            const char *is = "other";
            int k = 0;

            if (p->top != top || p->name != name) {
                continue;
            }
            all += p->n;
            while (k < nr_mod && addr - mod[k].base >= mod[k].size) {
                k++;
            }
            if (k == nr_mod && nr_mod < PARTS_MODULES && searches < 60) {
                CPUPartModule *m = &mod[k];

                memset(m, 0, sizeof(*m));
                searches++;
                if (cpu_part_dll(w, addr, m) || cpu_part_so(w, addr, m)) {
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

/* The threads that keep a CPU busy for more than a third of the time, at most three.  Before cpu_task_line(). */
static void cpu_part_lines(unsigned steps)
{
    Waits *w = g_new0(Waits, 1);
    bool done[TASK_NAMES] = { false };

    rcu_read_lock();
    w->cs = first_cpu;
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
        cpu_part_line(w, best);
    }
    rcu_read_unlock();
    memset(cpu_parts, 0, sizeof(cpu_parts));
    memset(cpu_parts_linux, 0, sizeof(cpu_parts_linux));
    memset(cpu_parts_lost, 0, sizeof(cpu_parts_lost));
    g_free(w);
}
