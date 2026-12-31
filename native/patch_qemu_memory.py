"""The memory of the app: how much is left, and Linux gives some back before it is full.  Run this after
patch_qemu_gputhread.py and before native/tcg/apply.py (all engines).

The Xbox gives an app 5 GB for everything together: the memory of Linux, translated code, pictures in the graphics card.
In a log from the Xbox, Steam had filled them: the graphics card needed seconds for one new picture, then said "out of
memory" for every one, and then the app was closed.

  1. The engine knows how much is left (UWP_MEM_LIMIT in the environment, and what the app tells it every second).
  2. QEMU has a "balloon" since 2008: Linux puts pages into it that it does not need, and has a driver for it in every
     distribution.  But on Windows QEMU never gave the memory back.  Now it does.  Pages come back when Linux takes them
     out again, after a restart of the virtual PC, and also if somebody uses them without asking.
  3. The memory valve: if less than about 300 MB are left, the balloon grows; later it shrinks again, little by little.
     It works if the virtual PC has the device virtio-balloon-pci (switch in the app's Settings).
  4. A new picture in the graphics card waits for a moment if there is no room for it, and only this one picture is
     refused if there is still none.

usage: python3 patch_qemu_memory.py [folder with the QEMU sources, normally qemu-src]
"""
import sys

root = (sys.argv[1] if len(sys.argv) > 1 else "qemu-src") + "/"
if not open(root + "VERSION").read().startswith("10.0"):
    print("patch_qemu_memory: only for QEMU 10.0, nothing changed")
    sys.exit(0)


def patch(path, old, new, what, count=1):
    s = open(root + path, encoding="utf-8").read()
    if s.count(old) != count:
        sys.exit("patch_qemu_memory: %s: expected %d match(es) in %s, found %d" % (what, count, path, s.count(old)))
    open(root + path, "w", encoding="utf-8", newline="\n").write(s.replace(old, new))
    print("patch_qemu_memory: %s OK" % what)


open(root + "include/system/uwp-memory.h", "w", encoding="utf-8", newline="\n").write(r'''/* UWP: the memory of the app, see native/patch_qemu_memory.py */
#ifndef SYSTEM_UWP_MEMORY_H
#define SYSTEM_UWP_MEMORY_H

#include "exec/cpu-common.h"

/* MB that the app may still use, INT_MAX if there is no limit.  Any thread. */
int uwp_memory_left(void);
/* What the system says: MB in use and the limit.  Any thread; the app calls it through qemu_dll_memory(). */
void uwp_memory_from_app(int used, int limit);
/* Somebody needs @mb now: the valve looks at once.  Any thread. */
void uwp_memory_want(int mb);
int uwp_memory_wanted(void);
extern void (*uwp_memory_kick)(void);
/* One line for the log */
const char *uwp_memory_text(char *buf, size_t size);
/* 32 MB that nobody uses, for a moment without any memory.  Use: true if it was there.  Fill: for later.  Any thread. */
bool uwp_memory_reserve_use(void);
void uwp_memory_reserve_fill(void);
#ifdef _WIN32
/* Memory for a part of a table that has its addresses already.  Without it the app ends: this takes the reserve, then it waits.  Any thread. */
bool uwp_memory_commit(void *p, size_t size);
#endif

/* Pages of the guest that are not in use.  With the lock of all devices. */
bool uwp_ram_lend(RAMBlock *rb, ram_addr_t offset);
bool uwp_ram_return(RAMBlock *rb, ram_addr_t offset);
void uwp_ram_return_all(void);
/* Any thread */
bool uwp_ram_lent(RAMBlock *rb, ram_addr_t offset);
void uwp_ram_need(RAMBlock *rb, ram_addr_t offset, ram_addr_t length);

#endif
''')

open(root + "system/uwp-memory.c.inc", "w", encoding="utf-8", newline="\n").write(r'''/* UWP: the memory of the app.  Included by physmem.c, see native/patch_qemu_memory.py */

#include "system/uwp-memory.h"
#ifdef _WIN32
#include <psapi.h>
#endif

/* ---- How much is left? ---- */

static int memory_limit = -1;       /* MB, 0: not known */
static int memory_extra;            /* MB that the system counts, and Windows does not say for this process */
static int memory_want;
void (*uwp_memory_kick)(void);

static int memory_env(const char *name)
{
#ifdef _WIN32
    /* getenv() does not see what the program has set after its start. */
    wchar_t n[40], v[16];
    int i;

    for (i = 0; name[i] && i < 39; i++) {
        n[i] = name[i];
    }
    n[i] = 0;
    return GetEnvironmentVariableW(n, v, ARRAY_SIZE(v)) - 1u < ARRAY_SIZE(v) - 1 ? wcstol(v, NULL, 10) : 0;
#else
    const char *v = getenv(name);

    return v ? atoi(v) : 0;
#endif
}

/* MB of this process alone */
static int memory_process(void)
{
#ifdef _WIN32
    static BOOL (WINAPI *info)(HANDLE, PROCESS_MEMORY_COUNTERS *, DWORD);
    static bool known;
    PROCESS_MEMORY_COUNTERS_EX c = { .cb = sizeof(c) };

    if (!qatomic_load_acquire(&known)) {
        HMODULE k = GetModuleHandleW(L"kernelbase.dll");

        info = k ? (void *)GetProcAddress(k, "K32GetProcessMemoryInfo") : NULL;
        qatomic_store_release(&known, true);
    }
    if (!info || !info(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&c, sizeof(c))) {
        return 0;
    }
    return (c.PrivateUsage ? c.PrivateUsage : c.WorkingSetSize) >> 20;      /* the second one is for Wine */
#else
    /* only for tests */
    long all, here = 0;
    FILE *f = fopen("/proc/self/statm", "r");

    if (!f || fscanf(f, "%ld %ld", &all, &here) != 2) {
        here = 0;
    }
    if (f) {
        fclose(f);
    }
    return here >> 8;
#endif
}

static int memory_get_limit(void)
{
    int limit = qatomic_read(&memory_limit);

    if (limit < 0) {
        limit = MAX(memory_env("UWP_MEM_LIMIT"), 0);
        qatomic_set(&memory_limit, limit);
    }
    return limit;
}

void uwp_memory_from_app(int used, int limit)
{
    int own = memory_process();

    if (limit > 0) {
        qatomic_set(&memory_limit, limit);
    }
    if (used > 0 && own > 0) {
        int extra = MIN(MAX(used - own, -400), 800), old = qatomic_read(&memory_extra);

        /* The two numbers are not from the same moment: up at once, down slowly. */
        qatomic_set(&memory_extra, extra > old ? extra : (old * 7 + extra) / 8);
    }
}

int uwp_memory_left(void)
{
    static int64_t last;
    static int left;
    int limit = memory_get_limit(), own;
    int64_t now;

    if (!limit) {
        return INT_MAX;
    }
    now = get_clock();
    if (now - qatomic_read(&last) > 5 * SCALE_MS || now < qatomic_read(&last)) {
        own = memory_process();
        if (!own) {
            return INT_MAX;
        }
        qatomic_set(&left, limit - own - qatomic_read(&memory_extra));
        qatomic_set(&last, now);
    }
    return qatomic_read(&left);
}

void uwp_memory_want(int mb)
{
    int old = qatomic_read(&memory_want);

    while (old < mb) {
        int seen = qatomic_cmpxchg(&memory_want, old, mb);

        if (seen == old) {
            void (*kick)(void) = qatomic_read(&uwp_memory_kick);

            if (kick) {
                kick();
            }
            break;
        }
        old = seen;
    }
}

int uwp_memory_wanted(void)
{
    return qatomic_xchg(&memory_want, 0);
}

/* ---- For bad times ---- */

#define MEMORY_RESERVE (32 * MiB)
static void *memory_reserve;

bool uwp_memory_reserve_use(void)
{
    void *p = qatomic_xchg(&memory_reserve, NULL);
    char text[80];

    if (!p) {
        return false;
    }
#ifdef _WIN32
    VirtualFree(p, 0, MEM_RELEASE);
#else
    g_free(p);
#endif
    fprintf(stderr, "memory: the reserve is in use (%s)\n", uwp_memory_text(text, sizeof(text)));
    fflush(stderr);
    return true;
}

void uwp_memory_reserve_fill(void)
{
    void *p;

    if (qatomic_read(&memory_reserve)) {
        return;
    }
#ifdef _WIN32
    p = VirtualAlloc(NULL, MEMORY_RESERVE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
    p = g_try_malloc(MEMORY_RESERVE);
#endif
    if (p && qatomic_cmpxchg(&memory_reserve, NULL, p)) {
#ifdef _WIN32
        VirtualFree(p, 0, MEM_RELEASE);
#else
        g_free(p);
#endif
    }
}

#ifdef _WIN32
bool uwp_memory_commit(void *p, size_t size)
{
    for (int wait = 0; !VirtualAlloc(p, size, MEM_COMMIT, PAGE_READWRITE); wait++) {
        if (wait == 300) {
            return false;
        }
        if (!uwp_memory_reserve_use()) {
            uwp_memory_want(200);
            Sleep(10);
        }
    }
    return true;
}
#endif

/* ---- Pages of the guest that are not in use ---- */

static RAMBlock *lent_block;
static unsigned long *lent_map;     /* a bit for each page */
static unsigned lent_pages;         /* how many bits are set */
static QemuMutex lent_lock;

static void *lent_host(ram_addr_t offset)
{
    return ramblock_ptr(lent_block, offset & TARGET_PAGE_MASK);
}

static bool lent_give(void *page)
{
#ifdef _WIN32
    return VirtualFree(page, TARGET_PAGE_SIZE, MEM_DECOMMIT);
#else
    /* For tests: nothing may touch it, as on Windows. */
    return madvise(page, TARGET_PAGE_SIZE, MADV_DONTNEED) == 0 &&
           mprotect(page, TARGET_PAGE_SIZE, PROT_NONE) == 0;
#endif
}

static bool lent_take(void *page)
{
#ifdef _WIN32
    return VirtualAlloc(page, TARGET_PAGE_SIZE, MEM_COMMIT, PAGE_READWRITE) != NULL;
#else
    return mprotect(page, TARGET_PAGE_SIZE, PROT_READ | PROT_WRITE) == 0;
#endif
}

/* Page number @n is needed; without memory for it, this waits for some. */
static bool lent_back(unsigned long n, bool wait)
{
    bool ok = true;

    for (int i = 0; ; i++) {
        qemu_mutex_lock(&lent_lock);
        if (test_bit(n, lent_map)) {
            ok = lent_take(lent_host((ram_addr_t)n << TARGET_PAGE_BITS));
            if (ok) {
                clear_bit(n, lent_map);
                qatomic_set(&lent_pages, lent_pages - 1);
            }
        } else {
            ok = true;
        }
        qemu_mutex_unlock(&lent_lock);
        if (ok || !wait || i == 500) {
            break;
        }
        if (uwp_memory_reserve_use()) {
            continue;
        }
        uwp_memory_want(200);
        g_usleep(10 * 1000);
    }
    return ok;
}

/* An access to a page that is lent (Linux tells QEMU first, but others need not do so) */
static bool lent_fault(uintptr_t addr)
{
    uintptr_t start, step, d;
    static int shown;

    if (!qatomic_read(&lent_block)) {
        return false;
    }
    start = (uintptr_t)lent_host(0);
    step = (uintptr_t)lent_host(TARGET_PAGE_SIZE) - start;      /* there can be gaps between the pages */
    d = addr - start;
    if (addr < start || d / step >= lent_block->max_length >> TARGET_PAGE_BITS || d % step >= TARGET_PAGE_SIZE) {
        return false;
    }
#ifdef _WIN32
    if (!test_bit(d / step, lent_map)) {
        /* Another thread was faster, or this is something else. */
        MEMORY_BASIC_INFORMATION m;

        return VirtualQuery((void *)addr, &m, sizeof(m)) == sizeof(m) && m.State == MEM_COMMIT &&
               (m.Protect & PAGE_READWRITE);
    }
#else
    if (!test_bit(d / step, lent_map)) {
        return false;
    }
#endif
    if (qatomic_fetch_inc(&shown) < 5) {
        fprintf(stderr, "memory valve: page %lu is used without a word\n", (unsigned long)(d / step));
    }
    return lent_back(d / step, true);
}

#ifdef _WIN32
static LONG CALLBACK lent_handler(PEXCEPTION_POINTERS info)
{
    EXCEPTION_RECORD *r = info->ExceptionRecord;

    return r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2 &&
           lent_fault(r->ExceptionInformation[1]) ? EXCEPTION_CONTINUE_EXECUTION : EXCEPTION_CONTINUE_SEARCH;
}
#else
static struct sigaction lent_old;

static void lent_handler(int sig, siginfo_t *info, void *context)
{
    if (info->si_code != SI_KERNEL && lent_fault((uintptr_t)info->si_addr)) {
        return;
    }
    if (lent_old.sa_flags & SA_SIGINFO) {
        lent_old.sa_sigaction(sig, info, context);
    } else {
        sigaction(sig, &lent_old, NULL);
    }
}
#endif

bool uwp_ram_lend(RAMBlock *rb, ram_addr_t offset)
{
    unsigned long n = offset >> TARGET_PAGE_BITS;
    bool ok = false;

    if (!lent_block) {
        if (!rb || !rb->host || rb->page_size != TARGET_PAGE_SIZE || qemu_real_host_page_size() != TARGET_PAGE_SIZE ||
            rb->max_length < 256 * MiB) {
            return false;
        }
        qemu_mutex_init(&lent_lock);
        lent_map = bitmap_new(rb->max_length >> TARGET_PAGE_BITS);
        qatomic_store_release(&lent_block, rb);
#ifdef _WIN32
        AddVectoredExceptionHandler(1, lent_handler);
#else
        struct sigaction sa = { .sa_sigaction = lent_handler, .sa_flags = SA_SIGINFO | SA_NODEFER };

        sigemptyset(&sa.sa_mask);
        sigaction(SIGSEGV, &sa, &lent_old);
#endif
    }
    if (rb != lent_block || offset >= rb->max_length) {
        return false;
    }
    qemu_mutex_lock(&lent_lock);
    if (!test_bit(n, lent_map)) {
        /* First the bit: another thread that uses the page now finds it. */
        set_bit(n, lent_map);
        ok = lent_give(lent_host(offset));
        if (ok) {
            qatomic_set(&lent_pages, lent_pages + 1);
        } else {
            clear_bit(n, lent_map);
        }
    }
    qemu_mutex_unlock(&lent_lock);
    return ok;
}

bool uwp_ram_return(RAMBlock *rb, ram_addr_t offset)
{
    return !qatomic_read(&lent_pages) || rb != lent_block || offset >= rb->max_length ||
           lent_back(offset >> TARGET_PAGE_BITS, false);
}

void uwp_ram_return_all(void)
{
    unsigned long n = 0, max, left = 0;
    unsigned all = qatomic_read(&lent_pages);

    if (!all) {
        return;
    }
    max = lent_block->max_length >> TARGET_PAGE_BITS;
    while ((n = find_next_bit(lent_map, max, n)) < max) {
        /* What does not work now happens when the page is used. */
        left += !lent_back(n++, false);
    }
    fprintf(stderr, "memory valve: Linux has all of its memory again (%u MB, %lu MB are missing for now)\n", all >> 8, left >> 8);
}

bool uwp_ram_lent(RAMBlock *rb, ram_addr_t offset)
{
    return qatomic_read(&lent_pages) && rb == lent_block && test_bit(offset >> TARGET_PAGE_BITS, lent_map);
}

/* Before Windows itself reads or writes there, for a disk for example: that would not end in lent_fault(). */
void uwp_ram_need(RAMBlock *rb, ram_addr_t offset, ram_addr_t length)
{
    if (likely(!qatomic_read(&lent_pages)) || rb != lent_block || !length) {
        return;
    }
    for (ram_addr_t n = offset >> TARGET_PAGE_BITS; n <= (offset + length - 1) >> TARGET_PAGE_BITS; n++) {
        if (test_bit(n, lent_map)) {
            lent_back(n, true);
        }
    }
}

const char *uwp_memory_text(char *buf, size_t size)
{
    int left = uwp_memory_left();

    if (left == INT_MAX) {
        snprintf(buf, size, "%d MB in use", memory_process());
    } else {
        snprintf(buf, size, "%d of %d MB in use, Linux has lent %u MB", memory_get_limit() - left, memory_get_limit(),
                 qatomic_read(&lent_pages) >> 8);
    }
    return buf;
}
''')

P = "system/physmem.c"
s = open(root + P, encoding="utf-8").read()
if '#include "qemu/units.h"' not in s:
    s = s.replace('#include "qemu/osdep.h"\n', '#include "qemu/osdep.h"\n#include "qemu/units.h"\n', 1)
s = s.rstrip("\n") + '\n\n#include "uwp-memory.c.inc"\n'
open(root + P, "w", encoding="utf-8", newline="\n").write(s)
patch(P, '#include "exec/ram_addr.h"\n', '#include "exec/ram_addr.h"\n#include "system/uwp-memory.h"\n', "declarations")
s = open(root + P, encoding="utf-8").read()
i = s.index("\nvoid *address_space_map(")
a = "    return qemu_ram_ptr_length(mr->ram_block, xlat, plen, true, is_write);\n"
if s.count(a, i) != 1:
    sys.exit("patch_qemu_memory: the end of address_space_map: found %d" % s.count(a, i))
j = s.index(a, i)
s = s[:j] + """    ptr = qemu_ram_ptr_length(mr->ram_block, xlat, plen, true, is_write);
    uwp_ram_need(mr->ram_block, xlat, *plen);
    return ptr;
""" + s[j + len(a):]
j = s.index("{\n", i)
s = s[:j] + "{\n    void *ptr;\n" + s[j + 2:]
open(root + P, "w", encoding="utf-8", newline="\n").write(s)
print("patch_qemu_memory: memory for devices OK")

# A saved state: such a page is a page of zeros.
patch("migration/ram.c", """    if (!buffer_is_zero(p, TARGET_PAGE_SIZE)) {
        return 0;
    }

    stat64_add(&mig_stats.zero_pages, 1);
""", """    if (!uwp_ram_lent(pss->block, offset) && !buffer_is_zero(p, TARGET_PAGE_SIZE)) {
        return 0;
    }

    stat64_add(&mig_stats.zero_pages, 1);
""", "saved states")
patch("migration/ram.c", '#include "exec/ram_addr.h"\n', '#include "exec/ram_addr.h"\n#include "system/uwp-memory.h"\n', "saved states, declarations")

B = "hw/virtio/virtio-balloon.c"
patch(B, """#define BALLOON_PAGE_SIZE  (1 << VIRTIO_BALLOON_PFN_SHIFT)
""", """#include "system/runstate.h"
#include "system/uwp-memory.h"

#define BALLOON_PAGE_SIZE  (1 << VIRTIO_BALLOON_PFN_SHIFT)
""", "balloon, declarations")
patch(B, """                if (vq == s->ivq) {
                    balloon_inflate_page(s, section.mr,
                                         section.offset_within_region, &pbp);
                } else if (vq == s->dvq) {
                    balloon_deflate_page(s, section.mr, section.offset_within_region);
                } else {
""", """                if (vq == s->ivq) {
                    uwp_ram_lend(section.mr->ram_block, section.offset_within_region);
                } else if (vq == s->dvq) {
                    uwp_ram_return(section.mr->ram_block, section.offset_within_region);
                } else {
""", "balloon, pages")
patch(B, "static void balloon_inflate_page(", "static void G_GNUC_UNUSED balloon_inflate_page(", "balloon, not used 1")
patch(B, "static void balloon_deflate_page(", "static void G_GNUC_UNUSED balloon_deflate_page(", "balloon, not used 2")
patch(B, """    virtio_add_feature(&f, VIRTIO_BALLOON_F_STATS_VQ);
""", """    virtio_add_feature(&f, VIRTIO_BALLOON_F_STATS_VQ);
    virtio_add_feature(&f, VIRTIO_BALLOON_F_MUST_TELL_HOST);
""", "balloon, order")
patch(B, """static void virtio_balloon_device_realize(DeviceState *dev, Error **errp)
{
""", """/*
 * The memory valve.  All numbers are MB.  @num_pages of the device is what Linux should lend, @actual is what it has lent.
 */
#define VALVE_LOW   320     /* less is left: Linux gives something */
#define VALVE_GOAL  480     /* ... until this is left */
#define VALVE_HIGH  640     /* more is left: Linux gets something back */
#define VALVE_MS    250

static QEMUTimer *valve_timer;
static bool valve_loaded;
/* The thread of the graphics card gives back what Direct3D only keeps for later; NULL: there is none.  See patch_qemu_x3d.py */
void (*uwp_graphics_trim)(void);

static void valve_kick(void)
{
    timer_mod_anticipate(valve_timer, qemu_clock_get_ms(QEMU_CLOCK_REALTIME));
}

static void valve_tick(void *opaque)
{
    VirtIOBalloon *s = VIRTIO_BALLOON(opaque);
    VirtIODevice *vdev = VIRTIO_DEVICE(s);
    static int64_t wait_until, moved, said, rest_until, trimmed = -100000;
    static int last_lent, said_want, lines;
    int64_t now = qemu_clock_get_ms(QEMU_CLOCK_REALTIME);
    int left = uwp_memory_left(), wanted = uwp_memory_wanted();
    int ram = get_current_ram_size() >> 20, most = MAX(MIN(ram / 3, ram - 1280), 0);
    int lent = s->actual >> 8, want = s->num_pages >> 8, coming, old = want;
    char text[80];

    timer_mod(valve_timer, now + VALVE_MS);
    if (!runstate_is_running() || !(vdev->status & VIRTIO_CONFIG_S_DRIVER_OK)) {
        return;
    }
    if (valve_loaded) {
        /* From a saved state: Linux still lends pages, but nobody knows which.  It gets them all back. */
        valve_loaded = false;
        if (want || lent) {
            virtio_balloon_to_target(s, get_current_ram_size());
        }
        return;
    }
    if (left == INT_MAX) {
        return;
    }
    if (left < 40) {
        uwp_memory_reserve_use();
    } else if (left > VALVE_GOAL) {
        uwp_memory_reserve_fill();
    }
    if (lent != last_lent) {
        last_lent = lent;
        moved = now;
    }
    /*
     * First what nobody needs: a game can leave some hundred MB in the heaps and in the reserves of Direct3D.
     * Again from time to time, as long as Linux has to do without a part of its memory.
     */
    if (uwp_graphics_trim && now - trimmed > (left < VALVE_LOW + 32 ? 30000 : 60000) && (left < VALVE_LOW + 32 || lent)) {
        trimmed = now;
        uwp_graphics_trim();
        if (left >= VALVE_LOW - 100 && !wanted) {
            return;
        }
    }
    /* What Linux has not given yet.  If it has nothing more, it is left alone for a while. */
    coming = want > lent ? want - lent : 0;
    if (coming && now - moved > 3000) {
        want = lent;
        coming = 0;
        rest_until = now + (left < 100 ? 3000 : 10000);
    }
    if ((left + coming < VALVE_LOW || left + coming < wanted) && now >= rest_until) {
        want = MAX(want, lent) + QEMU_ALIGN_UP(MAX(VALVE_GOAL, wanted + 160) - left - coming, 32);
        want = MIN(want, most);
        wait_until = now + 20000;
        if (!coming) {
            moved = now;
        }
    } else if (left > VALVE_HIGH && want > 0 && now > wait_until) {
        want = MAX(want - MIN(QEMU_ALIGN_UP(left - VALVE_HIGH, 32), left > 1000 ? 128 : 64), 0);
        wait_until = now + (left > 1000 ? 500 : 2000);
    }
    if (want != old) {
        virtio_balloon_to_target(s, (ram_addr_t)(ram - want) << 20);
        if (now - said > (++lines <= 40 ? 0 : 60000) && (abs(want - said_want) >= 64 || (!want && said_want))) {
            fprintf(stderr, "memory valve: Linux lends %d MB (%s)\\n", want, uwp_memory_text(text, sizeof(text)));
            fflush(stderr);
            said_want = want;
            said = now;
        }
    }
}

/*
 * For the log, once a minute: how Linux is doing with its memory.  Its driver tells that every VALVE_ASK seconds.  Called from the
 * thread that writes the times.
 */
#define VALVE_ASK   10

static VirtIOBalloon *valve_balloon;

void uwp_linux_memory_line(void);
void uwp_linux_memory_line(void)
{
    static uint64_t last[3];
    VirtIOBalloon *s = qatomic_read(&valve_balloon);
    uint64_t now[3], v[4];

    if (!s || s->stats[VIRTIO_BALLOON_S_MEMTOT] + 1 < 2) {
        return;
    }
    for (int i = 0; i < 3; i++) {
        now[i] = s->stats[i == 0 ? VIRTIO_BALLOON_S_SWAP_IN : i == 1 ? VIRTIO_BALLOON_S_SWAP_OUT : VIRTIO_BALLOON_S_MAJFLT];
        if (now[i] < last[i]) {
            last[i] = 0;
        }
    }
    v[0] = s->stats[VIRTIO_BALLOON_S_MEMFREE];
    v[1] = s->stats[VIRTIO_BALLOON_S_MEMTOT];
    v[2] = s->stats[VIRTIO_BALLOON_S_AVAIL];
    v[3] = s->stats[VIRTIO_BALLOON_S_CACHES];
    fprintf(stderr, "memory of Linux: %d of %d MB free, %d MB can be free, %d MB of files; %d MB came back from the swap file, "
            "%d MB went there, %u times something had to be read first\\n", (int)(v[0] >> 20), (int)(v[1] >> 20), (int)(v[2] >> 20),
            (int)(v[3] >> 20), (int)((now[0] - last[0]) >> 20), (int)((now[1] - last[1]) >> 20), (unsigned)(now[2] - last[2]));
    memcpy(last, now, sizeof(last));
}

static void virtio_balloon_device_realize(DeviceState *dev, Error **errp)
{
""", "the memory valve")
patch(B, """    reset_stats(s);
    s->stats_last_update = 0;
    qemu_register_resettable(OBJECT(dev));
}
""", """    reset_stats(s);
    s->stats_last_update = 0;
    qemu_register_resettable(OBJECT(dev));
    valve_timer = timer_new_ms(QEMU_CLOCK_REALTIME, valve_tick, s);
    timer_mod(valve_timer, qemu_clock_get_ms(QEMU_CLOCK_REALTIME) + VALVE_MS);
    qatomic_set(&uwp_memory_kick, valve_kick);
    if (!s->stats_timer) {
        s->stats_timer = timer_new_ms(QEMU_CLOCK_VIRTUAL, balloon_stats_poll_cb, s);
        s->stats_poll_interval = VALVE_ASK;
        balloon_stats_change_timer(s, VALVE_ASK);
    }
    qatomic_set(&valve_balloon, s);
    fprintf(stderr, "memory valve: on%s\\n", uwp_memory_left() == INT_MAX ? ", but the limit of the app is not known" : "");
}
""", "the memory valve, start")
patch(B, """    qemu_unregister_resettable(OBJECT(dev));
    if (s->free_page_bh) {
""", """    qemu_unregister_resettable(OBJECT(dev));
    qatomic_set(&uwp_memory_kick, NULL);
    qatomic_set(&valve_balloon, NULL);
    timer_free(valve_timer);
    valve_timer = NULL;
    if (s->free_page_bh) {
""", "the memory valve, end")
patch(B, """static int virtio_balloon_post_load_device(void *opaque, int version_id)
{
    VirtIOBalloon *s = VIRTIO_BALLOON(opaque);

""", """static bool valve_loaded;

static int virtio_balloon_post_load_device(void *opaque, int version_id)
{
    VirtIOBalloon *s = VIRTIO_BALLOON(opaque);

    valve_loaded = true;
""", "balloon, saved states")
patch(B, """    s->poison_val = 0;
}

static void virtio_balloon_set_status(""", """    s->poison_val = 0;
    /* The guest starts again, or its driver has stopped: all pages belong to it. */
    uwp_ram_return_all();
    s->num_pages = s->actual = 0;
}

static void virtio_balloon_set_status(""", "balloon, start of the guest")

# ---- pictures and buffers in the graphics card
V = "hw/display/virtio-gpu-virgl.c"
patch(V, """static void virgl_cmd_create_resource_2d(VirtIOGPU *g,
""", """#ifdef _WIN32
void uwp_d3d_trim(void);                    /* native/uwp_d3d.c */
#endif

/*
 * UWP: is there memory for this picture?  If the memory of the app is full, the graphics library needs seconds for each
 * attempt, and then the app is closed.  So Linux is asked for memory first (see valve_tick()), and only if there is
 * still none, this one picture does not exist.  With the lock of all devices.
 */
static bool uwp_room_for(struct virtio_gpu_ctrl_command *cmd, uint64_t bytes)
{
    static int64_t waited, G_GNUC_UNUSED trimmed;
    static unsigned refused;
    int need = MIN(bytes >> 20, 4096), left = uwp_memory_left();
    char text[80];

    if (likely(left == INT_MAX || left > 200 + need)) {
        return true;
    }
    uwp_memory_want(200 + need);
#ifdef _WIN32
    if (get_clock() - trimmed > 10 * NANOSECONDS_PER_SECOND) {
        bool unlocked = gpu_unlock();

        uwp_d3d_trim();
        gpu_lock(unlocked);
        trimmed = get_clock();
    }
#endif
    /* Not more than half of the time */
    if (get_clock() > waited) {
        int64_t start = get_clock(), now = start;

        while (now - start < 700 * SCALE_MS && uwp_memory_left() < 160 + need) {
            bool unlocked = gpu_unlock();

            g_usleep(5000);
            gpu_lock(unlocked);
            if (!unlocked) {
                break;
            }
            now = get_clock();
        }
        waited = now + (now - start);
    }
    left = uwp_memory_left();
    if (left > 60 + need || (!need && left > 24)) {
        return true;
    }
    if (++refused <= 20 || !(refused & (refused - 1))) {
        fprintf(stderr, "graphics: no memory for a picture of %d MB, number %u (%s)\\n", need, refused,
                uwp_memory_text(text, sizeof(text)));
        fflush(stderr);
    }
    cmd->error = VIRTIO_GPU_RESP_ERR_OUT_OF_MEMORY;
    return false;
}

#ifdef _WIN32
extern void (*uwp_graphics_short)(void);    /* native/patch_virgl_for_angle.py */

/* The graphics library has said "out of memory".  In the thread that draws, without the lock of all devices. */
static void uwp_no_graphics_memory(void)
{
    static unsigned n;
    static int64_t last;
    char text[80];

    if (++n <= 10 || !(n & (n - 1))) {
        fprintf(stderr, "graphics: out of memory, number %u (%s)\\n", n, uwp_memory_text(text, sizeof(text)));
        fflush(stderr);
    }
    uwp_memory_want(400);
    if (get_clock() - last > 2 * NANOSECONDS_PER_SECOND) {
        uwp_d3d_trim();
        for (int i = 0; i < 100 && !bql_locked() && uwp_memory_left() < 250; i++) {
            g_usleep(10 * 1000);
        }
        last = get_clock();
    }
}
#endif

static void virgl_cmd_create_resource_2d(VirtIOGPU *g,
""", "room for pictures")
patch(V, """    res = g_new0(struct virtio_gpu_virgl_resource, 1);
    res->base.width = c2d.width;
""", """    if (!uwp_room_for(cmd, (uint64_t)c2d.width * c2d.height * 4)) {
        return;
    }
    res = g_new0(struct virtio_gpu_virgl_resource, 1);
    res->base.width = c2d.width;
""", "room for pictures, 2D")
patch(V, """    res = g_new0(struct virtio_gpu_virgl_resource, 1);
    res->base.width = c3d.width;
""", """    /* target 0 is a buffer, its width is in bytes; for a picture 4 bytes per pixel are enough for an estimate */
    if (!uwp_room_for(cmd, c3d.target == 0 ? c3d.width :
                      (uint64_t)c3d.width * c3d.height * MAX(c3d.depth, 1) * MAX(c3d.array_size, 1) *
                      MAX(c3d.nr_samples, 1) * 4)) {
        return;
    }
    res = g_new0(struct virtio_gpu_virgl_resource, 1);
    res->base.width = c3d.width;
""", "room for pictures, 3D")
s = open(root + V, encoding="utf-8").read()
i = s.index("\nint virtio_gpu_virgl_init(")
a = "    ret = virgl_renderer_init("
if s.count(a, i) != 1:
    sys.exit("patch_qemu_memory: virgl_renderer_init: found %d" % s.count(a, i))
j = s.index(a, i)
s = s[:j] + "#ifdef _WIN32\n    uwp_graphics_short = uwp_no_graphics_memory;\n#endif\n" + s[j:]
open(root + V, "w", encoding="utf-8", newline="\n").write(s)
s = open(root + V, encoding="utf-8").read()
a = "#include <virglrenderer.h>\n"
if s.count(a) != 1:
    sys.exit("patch_qemu_memory: virglrenderer.h: found %d" % s.count(a))
s = s.replace(a, a + '#include "system/uwp-memory.h"\n')
open(root + V, "w", encoding="utf-8", newline="\n").write(s)
print("patch_qemu_memory: all OK")
