/*
 * windows.c.inc - why has Windows stopped, and in which driver does a CPU hang?  For the log
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * The memory of the guest is only read.  A driver is found from an address in it: its file is in memory from its first page on
 * ("MZ"), and says how large it is and which name it had when it was made.  A value on a stack counts as "called from there"
 * if it points into a driver and there is a call instruction before it.
 */

unsigned x86_windows_starts;            /* how often Windows has started */

typedef struct WinDriver {
    uint64_t base;
    uint32_t size, names, nr_names, nr_funcs;       /* the names of its functions, for the kernel itself */
    char name[40];
    uint32_t *func, *name_at;
    uint16_t *ord;
} WinDriver;

static QemuMutex win_say_lock;          /* for everything here: the threads of the CPUs and that of the log ask */

static void __attribute__((constructor)) win_say_init(void)
{
    qemu_mutex_init(&win_say_lock);
}

/* Only memory: never a device, which would do something, and wait for the lock of all devices */
static bool win_read(CPUState *cs, uint64_t at, void *to, size_t len)
{
    uint8_t *p = to;

    if (at + len < at) {
        return false;
    }
    while (len) {
        MemTxAttrs attrs = MEMTXATTRS_UNSPECIFIED;
        hwaddr page = cpu_get_phys_page_attrs_debug(cs, at & TARGET_PAGE_MASK, &attrs);
        size_t n = MIN(len, TARGET_PAGE_SIZE - (at & ~TARGET_PAGE_MASK));

        if (page == -1 || address_space_read(cs->as, page + (at & ~TARGET_PAGE_MASK), (MemTxAttrs) { .memory = 1 }, p, n) != MEMTX_OK) {
            return false;
        }
        at += n;
        p += n;
        len -= n;
    }
    return true;
}

/*
 * The functions with names.  A driver may have thrown away this part of its file when it was ready, and something else can be there
 * now: every number has to make sense.
 */
static void win_exports(CPUState *cs, WinDriver *d, uint32_t at)
{
    uint8_t dir[40];
    uint32_t funcs, names, f, n, o;

    d->nr_funcs = d->nr_names = 0;
    if (!at || at >= d->size || !win_read(cs, d->base + at, dir, sizeof(dir))) {
        return;
    }
    funcs = ldl_le_p(dir + 20);
    names = ldl_le_p(dir + 24);
    f = ldl_le_p(dir + 28);
    n = ldl_le_p(dir + 32);
    o = ldl_le_p(dir + 36);
    if (ldl_le_p(dir) || !funcs || funcs > 20000 || names > funcs || f >= d->size || n >= d->size || o >= d->size) {
        return;
    }
    d->func = g_renew(uint32_t, d->func, funcs);
    d->name_at = g_renew(uint32_t, d->name_at, names + 1);
    d->ord = g_renew(uint16_t, d->ord, names + 1);
    if (win_read(cs, d->base + f, d->func, 4 * funcs) && win_read(cs, d->base + n, d->name_at, 4 * names) &&
        win_read(cs, d->base + o, d->ord, 2 * names)) {
        d->nr_funcs = funcs;
        d->nr_names = names;
    }
}

/* The driver at this address.  The ones that were found stay in a list. */
static WinDriver *win_driver(CPUState *cs, uint64_t pc)
{
    static WinDriver list[64];
    static int n;
    static unsigned starts;
    uint64_t b = pc & ~0xfffull;

    if (pc >> 47 != 0x1ffff) {
        return NULL;
    }
    if (starts != qatomic_read(&x86_windows_starts)) {
        starts = qatomic_read(&x86_windows_starts);
        n = 0;                                          /* the drivers are at new places */
    }
    for (int i = 0; i < MIN(n, ARRAY_SIZE(list)); i++) {
        if (pc - list[i].base < list[i].size) {
            return &list[i];
        }
    }
    for (int k = 0; k < 16384; k++, b -= 4096) {
        uint8_t h[64], pe[264], cv[24 + 60], dir[28 * 4];
        uint32_t at, size;
        WinDriver *d;

        if (!win_read(cs, b, h, 64) || h[0] != 'M' || h[1] != 'Z') {
            continue;
        }
        at = ldl_le_p(h + 0x3c);
        if (at > 0xe00 || !win_read(cs, b + at, pe, sizeof(pe)) || ldl_le_p(pe) != 0x4550 || lduw_le_p(pe + 24) != 0x20b) {
            continue;
        }
        size = ldl_le_p(pe + 24 + 56);
        if (pc - b >= size) {
            continue;                                   /* a file in the memory of a larger one */
        }
        d = &list[n++ % ARRAY_SIZE(list)];
        g_free(d->func);
        g_free(d->name_at);
        g_free(d->ord);
        memset(d, 0, sizeof(*d));
        d->base = b;
        d->size = size;
        snprintf(d->name, sizeof(d->name), "%" PRIx64, b);
        /* "ataport.pdb" in the part for debuggers */
        at = ldl_le_p(pe + 24 + 160);
        if (at && at < size && win_read(cs, b + at, dir, sizeof(dir))) {
            for (int i = 0; i < MIN(4, (uint32_t)ldl_le_p(pe + 24 + 164) / 28); i++) {
                if (ldl_le_p(dir + 28 * i + 12) == 2 && (uint32_t)ldl_le_p(dir + 28 * i + 20) < size && win_read(cs, b + ldl_le_p(dir + 28 * i + 20), cv, sizeof(cv)) && !memcmp(cv, "RSDS", 4)) {
                    char *p;

                    cv[sizeof(cv) - 1] = 0;
                    p = strrchr((char *)cv + 24, '\\');
                    snprintf(d->name, sizeof(d->name), "%.39s", p ? p + 1 : (char *)cv + 24);
                    p = strstr(d->name, ".pdb");
                    if (p) {
                        *p = 0;
                    }
                }
            }
        }
        win_exports(cs, d, ldl_le_p(pe + 24 + 112));
        return d;
    }
    return NULL;
}

/* "ataport+1234", or "ntkrnlmp KeBugCheckEx+0 (3f7a20)": the last function with a name before this place */
static bool win_place(CPUState *cs, uint64_t pc, char *s, size_t len)
{
    WinDriver *d = win_driver(cs, pc);
    uint32_t at, best = 0, who = 0;
    char name[48];

    if (!d) {
        snprintf(s, len, "%" PRIx64, pc);
        return false;
    }
    at = pc - d->base;
    for (uint32_t i = 0; i < d->nr_names; i++) {
        uint32_t f = d->ord[i] < d->nr_funcs ? d->func[d->ord[i]] : 0;

        if (f <= at && f > best) {
            best = f;
            who = d->name_at[i];
        }
    }
    if (best && at - best < 0x4000 && win_read(cs, d->base + who, name, sizeof(name) - 1)) {
        name[sizeof(name) - 1] = 0;
        snprintf(s, len, "%s %s+%x (%x)", d->name, name, at - best, at);
    } else {
        snprintf(s, len, "%s+%x", d->name, at);
    }
    return true;
}

static bool win_called(CPUState *cs, uint64_t pc)
{
    uint8_t b[7];

    if (pc >> 47 != 0x1ffff || !win_read(cs, pc - 7, b, 7)) {
        return false;
    }
    /* call rel32; call [rip + x]; call reg; call [reg + x] */
    return b[2] == 0xe8 || (b[1] == 0xff && b[2] == 0x15) || (b[5] == 0xff && (b[6] & 0xf8) == 0xd0) || (b[4] == 0xff && (b[5] & 0xf8) == 0x50) ||
           (b[1] == 0xff && (b[2] & 0xf8) == 0x90);
}

static void win_stack(CPUState *cs, uint64_t pc, uint64_t sp, GString *g, int max)
{
    uint64_t v[64];
    char s[120];
    int n = 0;

    win_place(cs, pc, s, sizeof(s));
    g_string_append(g, s);
    sp &= ~7ull;
    for (int k = 0; k < 24 && n < max; k++, sp += sizeof(v)) {
        if (!win_read(cs, sp, v, sizeof(v))) {
            break;
        }
        for (int i = 0; i < 64 && n < max; i++) {
            if (win_called(cs, v[i]) && win_place(cs, v[i], s, sizeof(s))) {
                g_string_append_printf(g, "%s%s", n ? " < " : ", called from ", s);
                n++;
            }
        }
    }
}

/* In the thread of this CPU: where is it? */
static void windows_where(CPUState *cs, run_on_cpu_data data)
{
    CPUX86State *env = cpu_env(cs);
    g_autoptr(GString) g = g_string_new(NULL);

    if ((env->hflags & HF_CS64_MASK) && !(env->hflags & HF_CPL_MASK)) {
        QEMU_LOCK_GUARD(&win_say_lock);
        win_stack(cs, env->eip, env->regs[R_ESP], g, 12);
        fprintf(stderr, "Windows: CPU %d has been at level %d for %d s now, in %s\n", cs->cpu_index,
                (int)cpu_get_apic_tpr(env_archcpu(env)->apic_state), data.host_int, g->str);
    }
}

/* About 15 times per second, in the thread of the log */
static void cpu_windows_look(void)
{
    static struct {
        unsigned low;
        int64_t since;
        int said;
    } was[8];
    int64_t now = get_clock();
    CPUState *cs;

    CPU_FOREACH(cs) {
        DeviceState *apic = X86_CPU(cs)->apic_state;
        unsigned i = cs->cpu_index, low = qatomic_read(&cs->level_low);

        if (i >= ARRAY_SIZE(was) || !apic) {
            continue;
        }
        if (cs->halted || qatomic_read(&cs->time_in) == CPU_TIME_IDLE || low != was[i].low || cpu_get_apic_tpr(apic) < 2) {
            was[i].low = low;
            was[i].since = now;
            was[i].said = 0;
        } else if (now - was[i].since > (5 + 4ll * was[i].said) * NANOSECONDS_PER_SECOND && was[i].said < 5) {
            was[i].said++;
            async_run_on_cpu(cs, windows_where, RUN_ON_CPU_HOST_INT((now - was[i].since) / NANOSECONDS_PER_SECOND));
        }
    }
}

/*
 * Where does the kernel of Windows work?  Looks at the busy CPUs, one line per minute.  The names are those that a driver gives to
 * others, so a place is "behind this function", not always in it.
 */
#define WIN_SPOTS 4096
static struct {
    uint64_t at;
    unsigned n;
} win_spots[WIN_SPOTS];
static unsigned win_looks, win_looks_kernel;

static void win_spot_look(CPUState *cs)
{
    CPUX86State *env = cpu_env(cs);
    uint64_t at = env->eip & ~31ull;
    unsigned h = (uint32_t)(at >> 5) * 0x9e3779b1u >> 20;

    win_looks++;
    if (env->hflags & HF_CPL_MASK) {
        return;
    }
    win_looks_kernel++;
    for (int i = 0; i < 32; i++, h = (h + 1) % WIN_SPOTS) {
        if (!win_spots[h].n) {
            win_spots[h].at = at;
        }
        if (win_spots[h].at == at) {
            win_spots[h].n++;
            return;
        }
    }
}

unsigned x86_windows_vector[256];

/* How often comes which interrupt?  1f, 2f: Windows' own calls to itself, d1: its clock, e1: from another CPU, 50 to bf: devices */
static void win_vector_line(void)
{
    static int64_t since;
    int64_t now = qemu_clock_get_ns(QEMU_CLOCK_REALTIME);
    double s = since ? (now - since) / 1e9 : 60;
    g_autoptr(GString) g = g_string_new(NULL);
    unsigned n[256];

    memcpy(n, x86_windows_vector, sizeof(n));
    memset(x86_windows_vector, 0, sizeof(x86_windows_vector));
    since = now;
    for (int j = 0; j < 10 && s > 1; j++) {
        int best = 0;

        for (int i = 1; i < 256; i++) {
            best = n[i] > n[best] ? i : best;
        }
        if (n[best] < s) {
            break;
        }
        g_string_append_printf(g, "%s%02x %.0f", j ? ", " : "", best, n[best] / s);
        n[best] = 0;
    }
    if (g->len) {
        fprintf(stderr, "time, interrupts of Windows per second: %s\n", g->str);
    }
}

static void win_spot_line(unsigned steps)
{
    typedef struct {
        char s[100];
        unsigned n;
    } Func;
    Func *f = g_new0(Func, 1024);
    g_autoptr(GString) g = g_string_new(NULL);
    int n = 0, unknown = 0;

    win_vector_line();
    if (win_looks_kernel > 50 && steps) {
        QEMU_LOCK_GUARD(&win_say_lock);
        for (int i = 0; i < WIN_SPOTS; i++) {
            char s[120], *p;
            int k = 0;

            if (!win_spots[i].n) {
                continue;
            }
            if (unknown < 40) {
                unknown += !win_place(first_cpu, win_spots[i].at, s, sizeof(s));
            } else {
                strcpy(s, "?");
            }
            p = strchr(s, '+');
            if (p && strchr(s, ' ')) {
                *p = 0;                                 /* ntkrnlmp KeSetEvent */
            } else if (p && strlen(p) > 4) {
                strcpy(p + strlen(p) - 3, "...");       /* win32kfull+12...: 4 KB */
            }
            while (k < n && strcmp(f[k].s, s)) {
                k++;
            }
            if (k < 1024) {
                n = MAX(n, k + 1);
                pstrcpy(f[k].s, sizeof(f[k].s), s);
                f[k].n += win_spots[i].n;
            }
        }
        for (int j = 0; j < 24; j++) {
            int best = 0;

            for (int k = 1; k < n; k++) {
                best = f[k].n > f[best].n ? k : best;
            }
            if (!f[best].n) {
                break;
            }
            g_string_append_printf(g, "%s%s %.1f%%", j ? ", " : "", f[best].s, 100.0 * f[best].n / steps);
            f[best].n = 0;
        }
        fprintf(stderr, "time, the kernel of Windows (100%% is one CPU): %.0f%%, programs %.0f%%; it works at %s\n", 100.0 * win_looks_kernel / steps,
                100.0 * (win_looks - win_looks_kernel) / steps, g->str);
        /* The busiest places, 32 bytes each, with their code: most functions of Windows have no name here. */
        g_string_truncate(g, 0);
        for (int j = 0; j < 8; j++) {
            char s[120];
            uint8_t b[32];
            int best = 0;

            for (int i = 1; i < WIN_SPOTS; i++) {
                best = win_spots[i].n > win_spots[best].n ? i : best;
            }
            if (win_spots[best].n * 50 < steps) {
                break;
            }
            win_place(first_cpu, win_spots[best].at, s, sizeof(s));
            g_string_append_printf(g, "%s%s %.1f%%", j ? ", " : "", s, 100.0 * win_spots[best].n / steps);
            if (win_read(first_cpu, win_spots[best].at, b, sizeof(b))) {
                g_string_append(g, " [");
                for (int i = 0; i < sizeof(b); i++) {
                    g_string_append_printf(g, "%02x", b[i]);
                }
                g_string_append(g, "]");
            }
            win_spots[best].n = 0;
        }
        if (g->len) {
            fprintf(stderr, "time, the busiest places there: %s\n", g->str);
        }
    }
    memset(win_spots, 0, sizeof(win_spots));
    win_looks = win_looks_kernel = 0;
    g_free(f);
}

static const char *win_error_name(uint32_t e)
{
    static const struct {
        uint32_t e;
        const char *name;
    } names[] = {
        { 0x0a, "IRQL_NOT_LESS_OR_EQUAL" }, { 0x1a, "MEMORY_MANAGEMENT" }, { 0x1e, "KMODE_EXCEPTION_NOT_HANDLED" }, { 0x24, "NTFS_FILE_SYSTEM" },
        { 0x3b, "SYSTEM_SERVICE_EXCEPTION" }, { 0x4e, "PFN_LIST_CORRUPT" }, { 0x50, "PAGE_FAULT_IN_NONPAGED_AREA" }, { 0x7a, "KERNEL_DATA_INPAGE_ERROR" },
        { 0x7b, "INACCESSIBLE_BOOT_DEVICE" }, { 0x7e, "SYSTEM_THREAD_EXCEPTION_NOT_HANDLED" }, { 0x7f, "UNEXPECTED_KERNEL_MODE_TRAP" },
        { 0x9f, "DRIVER_POWER_STATE_FAILURE" }, { 0xc2, "BAD_POOL_CALLER" }, { 0xc4, "DRIVER_VERIFIER_DETECTED_VIOLATION" }, { 0xd1, "DRIVER_IRQL_NOT_LESS_OR_EQUAL" },
        { 0xef, "CRITICAL_PROCESS_DIED" }, { 0xfc, "ATTEMPTED_EXECUTE_OF_NOEXECUTE_MEMORY" }, { 0x101, "CLOCK_WATCHDOG_TIMEOUT" },
        { 0x109, "CRITICAL_STRUCTURE_CORRUPTION" }, { 0x10e, "VIDEO_MEMORY_MANAGEMENT_INTERNAL" }, { 0x133, "DPC_WATCHDOG_VIOLATION" },
        { 0x139, "KERNEL_SECURITY_CHECK_FAILURE" }, { 0x13a, "KERNEL_MODE_HEAP_CORRUPTION" }, { 0x154, "UNEXPECTED_STORE_EXCEPTION" },
        { 0x1ca, "SYNTHETIC_WATCHDOG_TIMEOUT" }, { 0xc000021a, "WINLOGON_FATAL_ERROR" },
    };

    for (int i = 0; i < ARRAY_SIZE(names); i++) {
        if (names[i].e == e) {
            return names[i].name;
        }
    }
    return "see the blue screen";
}

/* In the thread of a CPU that still runs when another one says that Windows has stopped */
static void windows_was(CPUState *cs, run_on_cpu_data data)
{
    CPUX86State *env = cpu_env(cs);
    g_autoptr(GString) g = g_string_new(NULL);

    if (env->hflags & HF_CPL_MASK) {
        g_string_append_printf(g, "a program (%" PRIx64 ")", (uint64_t)env->eip);
    } else {
        QEMU_LOCK_GUARD(&win_say_lock);
        win_stack(cs, env->eip, env->regs[R_ESP], g, 14);
    }
    fprintf(stderr, "Windows: CPU %d still ran, at level %d, in %s\n", cs->cpu_index, (int)cpu_get_apic_tpr(X86_CPU(cs)->apic_state), g->str);
}

/* Windows has stopped for good, and this CPU says so.  The others stand still in an NMI, or will soon: what were they doing? */
void x86_windows_stopped(CPUX86State *env, const uint64_t error[5])
{
    static int said;
    CPUState *me = env_cpu(env), *cs;

    if (said++ >= 5) {
        return;
    }
    QEMU_LOCK_GUARD(&win_say_lock);
    fprintf(stderr, "Windows has stopped with a blue screen: error %" PRIx64 " %s (%" PRIx64 ", %" PRIx64 ", %" PRIx64 ", %" PRIx64 ")\n",
            error[0], win_error_name(error[0]), error[1], error[2], error[3], error[4]);
    if ((uint32_t)error[0] == 0xef) {                   /* CRITICAL_PROCESS_DIED: the name stands somewhere in the EPROCESS */
        uint8_t p[0xc00];

        for (int k = 0; k + 64 <= sizeof(p) && win_read(me, error[1] + k, p + k, 64); k += 64) {
        }
        for (int i = 16; i < sizeof(p) - 5; i++) {
            if (!memcmp(p + i, ".exe", 5)) {
                int j = i;

                while (j > i - 12 && j > 0 && p[j - 1] > 32 && p[j - 1] < 127) {
                    j--;
                }
                if (j < i) {
                    fprintf(stderr, "Windows: the program was %s\n", (char *)p + j);
                    break;
                }
            }
        }
    }
    CPU_FOREACH(cs) {
        CPUX86State *e = cpu_env(cs);
        g_autoptr(GString) g = g_string_new(NULL);
        uint8_t idt[16], frame[40];
        uint64_t top;

        if (cs == me) {
            win_stack(cs, env->eip, env->regs[R_ESP], g, 24);
        } else if (!(e->hflags2 & HF2_NMI_MASK)) {
            async_run_on_cpu(cs, windows_was, RUN_ON_CPU_NULL);
            continue;
        } else if (win_read(cs, e->idt.base + 32, idt, 16) && (idt[4] & 7) && win_read(cs, e->tr.base + 0x24 + 8 * ((idt[4] & 7) - 1), &top, 8) &&
                   win_read(cs, (top & ~15ull) - 40, frame, 40)) {
            uint64_t pc = ldq_le_p(frame), sp = ldq_le_p(frame + 24);

            if (lduw_le_p(frame + 8) & 3) {
                g_string_append_printf(g, "a program (%" PRIx64 ")", pc);
            } else {
                win_stack(cs, pc, sp, g, 14);
            }
        } else {
            g_string_append(g, "?");
        }
        fprintf(stderr, "Windows: CPU %d%s at level %d was in %s\n", cs->cpu_index, cs == me ? " (this one says it)" : "",
                (int)cpu_get_apic_tpr(X86_CPU(cs)->apic_state), g->str);
    }
}

/*
 * ---- Programs of Windows that end with an error ----
 *
 * Windows stops with a blue screen if one of its own programs ends (csrss, services, lsass ...).  Why it ended is only known to
 * the program.  So the log says where an error of a program happened, when the kernel hands it over to the program
 * (KiUserExceptionDispatcher in ntdll), where a program gave up (int 0x29), and which program ended with an error.
 */
bool x86_windows_watch;
uint64_t x86_windows_dispatch;

typedef struct WinModule {
    uint64_t base;
    uint32_t size;
    char name[40];
} WinModule;

static void win_text(CPUState *cs, uint64_t at, char *to, size_t len)      /* UNICODE_STRING, only the part behind the last "\\" */
{
    uint8_t u[16], w[2 * 260];
    int n, first = 0, k = 0;

    to[0] = 0;
    if (!win_read(cs, at, u, 16)) {
        return;
    }
    n = MIN(lduw_le_p(u) / 2, 260);
    if (!n || !win_read(cs, ldq_le_p(u + 8), w, 2 * n)) {
        return;
    }
    for (int i = 0; i < n; i++) {
        if (w[2 * i] == '\\') {
            first = i + 1;
        }
    }
    for (int i = first; i < n && k < len - 1; i++) {
        to[k++] = w[2 * i] >= 32 && w[2 * i] < 127 ? w[2 * i] : '?';
    }
    to[k] = 0;
}

/* The name of the program and its modules, from the lists that it has itself */
static int win_modules(CPUX86State *env, char *program, size_t len, WinModule *m, int max)
{
    CPUState *cs = env_cpu(env);
    uint64_t teb = env->segs[R_GS].base, peb = 0, par = 0, ldr = 0, at, end;
    int n = 0;

    snprintf(program, len, "?");
    if (!win_read(cs, teb + 0x60, &peb, 8) || !peb || peb >> 47) {
        return 0;
    }
    if (win_read(cs, peb + 0x20, &par, 8) && par) {
        win_text(cs, par + 0x60, program, len);
    }
    if (!win_read(cs, peb + 0x18, &ldr, 8) || !ldr || !win_read(cs, end = ldr + 0x20, &at, 8)) {
        return 0;
    }
    for (int k = 0; k < 400 && at && at != end && n < max; k++) {
        uint8_t e[0x38];        /* from the link in the list (0x10) to the length of the module (0x40) */

        if (!win_read(cs, at, e, sizeof(e))) {
            break;
        }
        m[n].base = ldq_le_p(e + 0x20);
        m[n].size = ldl_le_p(e + 0x30);
        win_text(cs, at + 0x48, m[n].name, sizeof(m[n].name));
        n += m[n].base != 0;
        at = ldq_le_p(e);
    }
    return n;
}

/* The functions of a module that have names */
static void win_functions(CPUState *cs, WinDriver *d)
{
    uint8_t h[64], pe[264];
    uint32_t at;

    d->nr_names = d->nr_funcs = 0;
    if (!win_read(cs, d->base, h, 64) || h[0] != 'M' || h[1] != 'Z' || (at = ldl_le_p(h + 0x3c)) > 0xe00 || !win_read(cs, d->base + at, pe, sizeof(pe)) ||
        ldl_le_p(pe) != 0x4550 || lduw_le_p(pe + 24) != 0x20b) {
        return;
    }
    d->size = ldl_le_p(pe + 24 + 56);
    win_exports(cs, d, ldl_le_p(pe + 24 + 112));
}

static const WinModule *win_module(const WinModule *m, int n, uint64_t pc)
{
    for (int i = 0; i < n; i++) {
        if (pc - m[i].base < m[i].size) {
            return &m[i];
        }
    }
    return NULL;
}

static void win_user_place(CPUState *cs, const WinModule *m, int n, uint64_t pc, GString *g)
{
    static WinDriver d;         /* the last module that was asked for */
    const WinModule *o = win_module(m, n, pc);
    uint32_t at, best = 0, who = 0;
    char name[48];

    if (!o) {
        g_string_append_printf(g, "%" PRIx64, pc);
        return;
    }
    if (d.base != o->base || strcmp(d.name, o->name)) {
        d.base = o->base;
        snprintf(d.name, sizeof(d.name), "%s", o->name);
        win_functions(cs, &d);
    }
    at = pc - o->base;
    for (uint32_t i = 0; i < d.nr_names; i++) {
        uint32_t f = d.ord[i] < d.nr_funcs ? d.func[d.ord[i]] : 0;

        if (f <= at && f > best) {
            best = f;
            who = d.name_at[i];
        }
    }
    if (best && at - best < 0x4000 && win_read(cs, d.base + who, name, sizeof(name) - 1)) {
        name[sizeof(name) - 1] = 0;
        g_string_append_printf(g, "%s %s+%x (%x)", o->name, name, at - best, at);
    } else {
        g_string_append_printf(g, "%s+%x", o->name, at);
    }
}

static void win_user_stack(CPUState *cs, const WinModule *m, int n, uint64_t sp, GString *g, int max)
{
    uint64_t v[64];
    int k = 0;

    sp &= ~7ull;
    for (int i = 0; i < 16 && k < max; i++, sp += sizeof(v)) {
        if (!win_read(cs, sp, v, sizeof(v))) {
            break;
        }
        for (int j = 0; j < 64 && k < max; j++) {
            uint8_t b[7];

            if (win_module(m, n, v[j]) && win_read(cs, v[j] - 7, b, 7) &&
                (b[2] == 0xe8 || (b[1] == 0xff && b[2] == 0x15) || (b[5] == 0xff && (b[6] & 0xf8) == 0xd0) || (b[4] == 0xff && (b[5] & 0xf8) == 0x50) ||
                 (b[1] == 0xff && (b[2] & 0xf8) == 0x90))) {
                g_string_append(g, k++ ? " < " : ", called from ");
                win_user_place(cs, m, n, v[j], g);
            }
        }
    }
}

static void win_registers(CPUX86State *env, GString *g)
{
    static const char *const names[] = { "ax", "cx", "dx", "bx", "sp", "bp", "si", "di" };

    for (int i = 0; i < 16; i++) {
        if (i < 8) {
            g_string_append_printf(g, "%sr%s %" PRIx64, i ? ", " : "", names[i], (uint64_t)env->regs[i]);
        } else {
            g_string_append_printf(g, ", r%d %" PRIx64, i, (uint64_t)env->regs[i]);
        }
    }
}

/*
 * Reason 10: the target of a call is not the start of a function, says the table of all functions of the program (Control Flow Guard).
 * ntdll looks it up with "mov r11, [table]; mov r10, rcx; shr r10, 9; mov r11, [r11 + r10 * 8]; mov r10, rcx; shr r10, 3", so
 * r10 still has the target, and r11 what was in the table.  What is there now?
 */
static void win_guard(CPUState *cs, const WinModule *m, int n, uint64_t pc, uint64_t r10, uint64_t r11, GString *g)
{
    static const uint8_t code[] = { 0x4c, 0x8b, 0xd1, 0x49, 0xc1, 0xea, 0x09, 0x4f, 0x8b, 0x1c, 0xd3 };
    uint8_t b[4096 + 32];
    uint64_t base = 0, table = 0, now = 0, target = r10 << 3;

    g_string_append(g, "; the call was to ");
    win_user_place(cs, m, n, target, g);
    for (uint64_t at = (pc & ~0xfffull) - 0x2000; at < pc + 0x2000 && !base; at += 4096) {
        if (!win_read(cs, at, b, sizeof(b))) {
            continue;
        }
        for (int i = 7; i < 4096 + 16; i++) {
            if (!memcmp(b + i, code, sizeof(code)) && b[i - 7] == 0x4c && b[i - 6] == 0x8b && b[i - 5] == 0x1d) {
                base = at + i + (int32_t)ldl_le_p(b + i - 4);
                break;
            }
        }
    }
    if (base && win_read(cs, base, &table, 8) && win_read(cs, table + (target >> 9) * 8, &now, 8)) {
        g_string_append_printf(g, "; the table had %" PRIx64 ", now it has %" PRIx64, r11, now);
    }
}

static bool win_important(const char *p)
{
    static const char *const names[] = { "csrss.exe", "wininit.exe", "services.exe", "lsass.exe", "winlogon.exe" };

    for (int i = 0; i < ARRAY_SIZE(names); i++) {
        if (!g_ascii_strcasecmp(p, names[i])) {
            return true;
        }
    }
    return false;
}

/* A program of Windows goes to the kernel */
void x86_windows_enter(CPUX86State *env, unsigned reason)
{
    static WinModule m[256];
    static int said_end, said_fail;
    CPUState *cs = env_cpu(env);
    char program[60];
    int n;

    if (!qatomic_read(&x86_windows_dispatch) && reason >= 256 && env->regs[R_EAX] < 0x1000 && (env->hflags & HF_CS64_MASK)) {
        static unsigned looks;

        if (!(qatomic_fetch_inc(&looks) & 255)) {       /* where does ntdll have its KiUserExceptionDispatcher? */
            static WinDriver d;

            QEMU_LOCK_GUARD(&win_say_lock);
            n = win_modules(env, program, sizeof(program), m, ARRAY_SIZE(m));
            for (int i = 0; i < n; i++) {
                if (!g_ascii_strcasecmp(m[i].name, "ntdll.dll")) {
                    d.base = m[i].base;
                    win_functions(cs, &d);
                    for (uint32_t k = 0; k < d.nr_names; k++) {
                        char name[28] = "";

                        if (win_read(cs, d.base + d.name_at[k], name, 26) && !strcmp(name, "KiUserExceptionDispatcher") && d.ord[k] < d.nr_funcs) {
                            qatomic_set(&x86_windows_dispatch, d.base + d.func[d.ord[k]]);
                        }
                    }
                }
            }
        }
    }
    if (reason == 0x29 && said_fail < 30) {
        g_autoptr(GString) g = g_string_new(NULL);

        QEMU_LOCK_GUARD(&win_say_lock);
        said_fail++;
        n = win_modules(env, program, sizeof(program), m, ARRAY_SIZE(m));
        win_user_place(cs, m, n, env->eip, g);
        win_user_stack(cs, m, n, env->regs[R_ESP], g, 10);
        fprintf(stderr, "Windows: %s gave up (int 29, reason %x) in %s\n", program, (uint32_t)env->regs[R_ECX], g->str);
        g_string_truncate(g, 0);
        win_registers(env, g);
        if ((uint32_t)env->regs[R_ECX] == 10) {
            win_guard(cs, m, n, env->eip, env->regs[10], env->regs[11], g);
        }
        fprintf(stderr, "Windows: its registers: %s\n", g->str);
    } else if (reason == 256 + 0x2c && said_end < 60) {         /* NtTerminateProcess(which, with what) */
        uint32_t with = env->regs[R_EDX];
        uint64_t which = env->regs[10];

        QEMU_LOCK_GUARD(&win_say_lock);
        if ((with >> 28) == 0xc || (which + 1 <= 1 && (n = win_modules(env, program, sizeof(program), m, ARRAY_SIZE(m)), win_important(program)))) {
            g_autoptr(GString) g = g_string_new(NULL);

            said_end++;
            n = win_modules(env, program, sizeof(program), m, ARRAY_SIZE(m));
            win_user_stack(cs, m, n, env->regs[R_ESP], g, 10);
            fprintf(stderr, "Windows: %s ends %s with %x%s\n", program, which + 1 <= 1 ? "itself" : "another program", with, g->str);
        }
    }
}

/* The kernel hands an error over to the program: RSP -> the registers (CONTEXT), and behind them the error (EXCEPTION_RECORD) */
void x86_windows_exception(CPUX86State *env)
{
    static WinModule m[256];
    static uint64_t was[40];
    static unsigned said;
    CPUState *cs = env_cpu(env);
    uint8_t c[0x100], e[0x30], b[16];
    uint64_t pc, sp;
    uint32_t code;
    char program[60];
    int n;

    if (said >= ARRAY_SIZE(was) || !win_read(cs, env->regs[R_ESP] + 0x4f0, e, sizeof(e)) || !win_read(cs, env->regs[R_ESP], c, sizeof(c))) {
        return;
    }
    code = ldl_le_p(e);
    pc = ldq_le_p(c + 0xf8);
    sp = ldq_le_p(c + 0x98);
    if ((code >> 28) == 0xc || (code >= 0x80000002 && code <= 0x80000004)) {
        g_autoptr(GString) g = g_string_new(NULL);
        g_autoptr(GString) r = g_string_new(NULL);

        QEMU_LOCK_GUARD(&win_say_lock);
        for (int i = 0; i < MIN(said, ARRAY_SIZE(was)); i++) {
            if (was[i] == pc) {
                return;
            }
        }
        if (said >= ARRAY_SIZE(was)) {
            return;
        }
        was[said++] = pc;
        n = win_modules(env, program, sizeof(program), m, ARRAY_SIZE(m));
        win_user_place(cs, m, n, pc, g);
        win_user_stack(cs, m, n, sp, g, 10);
        fprintf(stderr, "Windows: %s has error %x", program, code);
        if (code == 0xc0000005 || code == 0xc0000006) {
            uint64_t how = ldq_le_p(e + 0x20);

            fprintf(stderr, " (it %s %" PRIx64 ")", how == 1 ? "writes to" : how == 8 ? "runs" : "reads", ldq_le_p(e + 0x28));
        }
        fprintf(stderr, " in %s\n", g->str);
        for (int i = 0; i < 16; i++) {
            static const char *const names[] = { "ax", "cx", "dx", "bx", "sp", "bp", "si", "di", "8", "9", "10", "11", "12", "13", "14", "15" };

            g_string_append_printf(r, "%sr%s %" PRIx64, i ? ", " : "", names[i], ldq_le_p(c + 0x78 + 8 * i));
        }
        g_string_append_printf(r, ", flags %x, mxcsr %x; the code there:", ldl_le_p(c + 0x44), ldl_le_p(c + 0x34));
        if (win_read(cs, pc, b, sizeof(b))) {
            for (int i = 0; i < 16; i++) {
                g_string_append_printf(r, " %02x", b[i]);
            }
        }
        fprintf(stderr, "Windows: its registers: %s\n", r->str);
    }
}
