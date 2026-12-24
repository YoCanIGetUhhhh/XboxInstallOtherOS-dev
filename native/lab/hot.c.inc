/*
 * hot.c.inc - which blocks run often?
 *
 * Generated code is in memory in the order in which it was made.  Most blocks run only a few times, and the ones that run
 * all the time are somewhere in between, one here and one there: in more than 100 MB.  The CPU then has to load a page
 * table entry and some cache lines for nearly each of them.
 *
 * So a thread looks some hundred times per second which block each virtual CPU is in.  The keys of these blocks are kept
 * in a file.  After the next start they are translated once more, into regions of their own (tcg_region_swap()), and from
 * then on they are found there: see store.c.inc.
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#include "qemu/atomic.h"
#include "qemu/notify.h"
#include "qemu/rcu.h"
#include "qemu/thread.h"
#include "qemu/timer.h"
#include "system/runstate.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <semaphore.h>
#include <signal.h>
#include <ucontext.h>
#endif

#define HOT_MAGIC   0x31746f486b6c4254ull   /* TBlkHot1 */
#define HOT_BITS    17
#define HOT_SLOTS   (1u << HOT_BITS)
#define HOT_MAX     (HOT_SLOTS / 2)         /* in the file */
#define HOT_MIN     2                       /* times that a block was seen */
#define HOT_SAVE    (10 * NANOSECONDS_PER_SECOND)

struct hot_slot {
    uint32_t key1;                          /* see tb_store_key1() */
    uint32_t count;
};

/* The file has room for two of these.  The older one is written, so one of them is always complete. */
struct hot_file {
    uint64_t magic;
    uint64_t number;
    uint64_t nb;
    uint64_t hash;                          /* of the other fields and the slots */
    struct hot_slot slots[HOT_MAX];
};

static struct {
    struct hot_slot *slots;
    unsigned nb, nb_saved_samples, nb_samples;
    FILE *file;
    uint64_t number;
    QemuSemaphore quit;
    QemuThread thread;
} hot;

static struct hot_slot *hot_find(uint32_t key1)
{
    uint32_t i = key1 * 0x9e3779b9u >> (32 - HOT_BITS);

    while (qatomic_read(&hot.slots[i].count) && qatomic_read(&hot.slots[i].key1) != key1) {
        i = (i + 1) & (HOT_SLOTS - 1);
    }
    return &hot.slots[i];
}

static void hot_thread_init(void);

/* Does the code with this key belong into the regions for blocks that run often? */
static bool tb_is_hot(uint32_t key1)
{
    hot_thread_init();
    return hot.slots && qatomic_read(&hot_find(key1)->count) >= HOT_MIN;
}

static void hot_add(uint32_t key1, uint32_t count)
{
    struct hot_slot *s = hot_find(key1);

    if (!s->count) {
        if (hot.nb >= HOT_SLOTS / 4 * 3) {
            return;
        }
        hot.nb++;
        qatomic_set(&s->key1, key1);
        smp_wmb();
    }
    qatomic_set(&s->count, MIN(s->count + count, UINT16_MAX));
}

static uint64_t hot_hash(const struct hot_file *f)
{
    uint64_t h = f->number ^ f->nb * 0x9e3779b97f4a7c15ull;

    for (size_t i = 0; i < f->nb; i++) {
        h = (h ^ f->slots[i].key1 ^ (uint64_t)f->slots[i].count << 32) * 0x9e3779b97f4a7c15ull;
        h ^= h >> 32;
    }
    return h;
}

static void hot_load(void)
{
    struct hot_file *f = g_new(struct hot_file, 2), *best = NULL;

    for (int i = 0; i < 2; i++) {
        size_t head = offsetof(struct hot_file, slots);

        if (fseek(hot.file, i * sizeof(*f), SEEK_SET) == 0 && fread(&f[i], 1, head, hot.file) == head &&
            f[i].magic == HOT_MAGIC && f[i].nb <= HOT_MAX &&
            fread(f[i].slots, sizeof(f->slots[0]), f[i].nb, hot.file) == f[i].nb &&
            f[i].hash == hot_hash(&f[i]) && (!best || f[i].number > best->number)) {
            best = &f[i];
        }
    }
    if (best) {
        /* Forget what is seldom used some day. */
        unsigned shift = best->nb > HOT_MAX / 4 * 3;

        hot.number = best->number;
        for (size_t i = 0; i < best->nb; i++) {
            if (best->slots[i].count >> shift) {
                hot_add(best->slots[i].key1, best->slots[i].count >> shift);
            }
        }
    }
    g_free(f);
}

static void hot_save(void)
{
    struct hot_file *f;
    unsigned min = 1;

    if (hot.nb_saved_samples == hot.nb_samples) {
        return;
    }
    hot.nb_saved_samples = hot.nb_samples;
    f = g_new(struct hot_file, 1);
    do {
        f->nb = 0;
        for (unsigned i = 0; i < HOT_SLOTS; i++) {
            if (hot.slots[i].count >= min) {
                if (f->nb == HOT_MAX) {
                    f->nb++;
                    break;
                }
                f->slots[f->nb++] = hot.slots[i];
            }
        }
        min++;
    } while (f->nb > HOT_MAX);
    f->magic = HOT_MAGIC;
    f->number = ++hot.number;
    f->hash = hot_hash(f);
    if (fseek(hot.file, (hot.number & 1) * sizeof(*f), SEEK_SET) == 0) {
        fwrite(f, 1, offsetof(struct hot_file, slots[f->nb]), hot.file);
        fflush(hot.file);
    }
    g_free(f);
}

/* Where is this virtual CPU? */
#ifdef _WIN32
static uintptr_t hot_sample(CPUState *cpu)
{
    static HANDLE threads[256];
    HANDLE h = threads[cpu->cpu_index & 255];
    CONTEXT c;
    uintptr_t pc = 0;

    if (!h) {
        h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, cpu->thread_id);
        threads[cpu->cpu_index & 255] = h;
    }
    /* It can have any lock while it does not run: nothing else may happen here. */
    if (h && SuspendThread(h) != (DWORD)-1) {
        c.ContextFlags = CONTEXT_CONTROL;
        if (GetThreadContext(h, &c)) {
            pc = c.Rip;
        }
        ResumeThread(h);
    }
    return pc;
}

static void hot_thread_init(void)
{
}

static bool hot_wait(void)
{
    static HANDLE timer;
    static bool started;
    LARGE_INTEGER t = { .QuadPart = -20000 };       /* 2 ms */

    if (!started) {
        started = true;
        /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, from Windows 10 1803 on */
        timer = CreateWaitableTimerExW(NULL, NULL, 2, TIMER_ALL_ACCESS);
    }
    if (timer && SetWaitableTimer(timer, &t, 0, NULL, NULL, FALSE)) {
        WaitForSingleObject(timer, 100);
        return qemu_sem_timedwait(&hot.quit, 0) != 0;
    }
    return qemu_sem_timedwait(&hot.quit, 2) != 0;
}
#else
static sem_t hot_seen;
static uintptr_t hot_seen_pc;
static bool hot_unblocked[256];

static void hot_signal(int sig, siginfo_t *info, void *context)
{
    qatomic_set(&hot_seen_pc, (uintptr_t)((ucontext_t *)context)->uc_mcontext.gregs[REG_RIP]);
    sem_post(&hot_seen);
}

static uintptr_t hot_sample(CPUState *cpu)
{
    static bool started;
    struct timespec t;

    if (!started) {
        struct sigaction sa = { .sa_sigaction = hot_signal, .sa_flags = SA_SIGINFO | SA_RESTART };

        started = true;
        sem_init(&hot_seen, 0, 0);
        sigaction(SIGRTMIN + 7, &sa, NULL);
        smp_wmb();
    }
    if (!qatomic_read(&hot_unblocked[cpu->cpu_index & 255]) || pthread_kill(cpu->thread->thread, SIGRTMIN + 7)) {
        return 0;
    }
    clock_gettime(CLOCK_REALTIME, &t);
    t.tv_sec++;
    return sem_timedwait(&hot_seen, &t) ? 0 : qatomic_read(&hot_seen_pc);
}

static bool hot_wait(void)
{
    return qemu_sem_timedwait(&hot.quit, 1) != 0;
}

/* The threads of QEMU have all signals blocked. */
static void hot_thread_init(void)
{
    if (hot.slots && !hot_unblocked[current_cpu->cpu_index & 255]) {
        sigset_t set;

        sigemptyset(&set);
        sigaddset(&set, SIGRTMIN + 7);
        pthread_sigmask(SIG_UNBLOCK, &set, NULL);
        qatomic_set(&hot_unblocked[current_cpu->cpu_index & 255], true);
    }
}
#endif

static void *hot_thread(void *arg)
{
    int64_t saved = get_clock();
    unsigned nb;
    size_t size;

    rcu_register_thread();
    while (hot_wait()) {
        CPUState *cpu;

        rcu_read_lock();
        CPU_FOREACH(cpu) {
            TranslationBlock *tb;
            uintptr_t pc;

            if (!qatomic_read(&cpu->created) || qatomic_read(&cpu->halted)) {
                continue;
            }
            pc = hot_sample(cpu);
            if (!in_code_gen_buffer((const void *)(pc - tcg_splitwx_diff))) {
                continue;
            }
            tb = tcg_tb_lookup(pc);
            if (tb && tb->key) {
                hot_add(tb->key1, 1);
                hot.nb_samples++;
            }
        }
        rcu_read_unlock();
        if (get_clock() - saved > HOT_SAVE) {
            hot_save();
            saved = get_clock();
        }
    }
    hot_save();
    nb = tcg_region_nb_hot(&size);
    fprintf(stderr, "translations: %u of those that run often are together (%zu KB), %u blocks were seen\n", nb, size >> 10, hot.nb);
    fclose(hot.file);
    rcu_unregister_thread();
    return NULL;
}

static void hot_exit(Notifier *n, void *data)
{
    qemu_sem_post(&hot.quit);
    qemu_thread_join(&hot.thread);
}

static FILE *hot_open(void)
{
#ifdef _WIN32
    /* getenv() does not see what the program has set after its start. */
    wchar_t path[600];
    DWORD n = GetEnvironmentVariableW(L"UWP_TB_STORE", path, ARRAY_SIZE(path) - 8);
    FILE *f;

    if (n == 0 || n >= ARRAY_SIZE(path) - 8) {
        return NULL;
    }
    wcscat(path, L".hot");
    f = _wfopen(path, L"r+b");
    return f ? f : _wfopen(path, L"w+b");
#else
    const char *store = getenv("UWP_TB_STORE");
    g_autofree char *path = store && store[0] ? g_strconcat(store, ".hot", NULL) : NULL;
    FILE *f = path ? fopen(path, "r+b") : NULL;

    return f || !path ? f : fopen(path, "w+b");
#endif
}

/* After tcg_store_start() */
static void hot_start(void)
{
    static Notifier notifier = { .notify = hot_exit };
    const char *s = getenv("UWP_HOT");

    if (!tcg_store_enabled || (s && s[0] == '0') || !(hot.file = hot_open())) {
        return;
    }
    hot.slots = g_new0(struct hot_slot, HOT_SLOTS);
    hot_load();
    qemu_sem_init(&hot.quit, 0);
    qemu_thread_create(&hot.thread, "tb-hot", hot_thread, NULL, QEMU_THREAD_JOINABLE);
    qemu_register_shutdown_notifier(&notifier);
}
