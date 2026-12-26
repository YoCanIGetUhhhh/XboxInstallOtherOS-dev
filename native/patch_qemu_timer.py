"""Exact timers on Windows, applied to qemu-src after patch_qemu_extras.py (all engines).

A wait with a time limit ends with one of the ticks of Windows' clock: that is 1 ms if the system grants it, and 15.6 ms if
not, and QEMU rounds the limit up to a whole millisecond first. Every timer of the virtual machine depends on this: the
programs that show 30 or 60 pictures per second, sound, and the clock tick of Linux itself.
Now a high resolution timer (Windows 10 1803 and later) is one more thing that the main loop waits for. The first wait also
measures both ways and writes one line to the log.

On the Xbox such a timer comes with the ticks of the clock, too (1 ms takes 2.0 ms with it and 1.8 ms without it, in all logs,
and a tick comes every 2.00 ms), and every call into the system costs a lot there: 72 to 80 % of the times when a look at the
main thread found it at work, it was setting this timer (log of 1.2.118.0; the same programs on a test machine: a tenth of that
time). If it is no better, a normal timer is set once, which then comes with every tick by itself. The main loop waits for the next tick if something is due in less time than there is between
two ticks, and otherwise with a time limit that is not too long. A virtual CPU that sets a timer (Linux does that all the time) only has to
wake the main thread if that would not wake up with the next tick anyway."""

def patch(path, old, new, what):
    s = open(path).read()
    if s.count(old) != 1:
        raise SystemExit("patch_qemu_timer: could not find %s in %s (found %d)" % (what, path, s.count(old)))
    open(path, "w").write(s.replace(old, new, 1))
    print("patch_qemu_timer: %s OK" % what)

p = "qemu-src/util/main-loop.c"
patch(p, "/***********************************************************/\n/* Wait objects support */\n", r'''/***********************************************************/
/* UWP: exact timers, see native/patch_qemu_timer.py */
static HANDLE uwp_timer;
static int64_t uwp_timer_armed;     /* the moment for which it is set */
static bool uwp_ticks;              /* it comes by itself with every tick of the clock */
static int64_t uwp_tick_ns = SCALE_MS;  /* the time between two ticks */
static bool uwp_tick_old;           /* it may have come when nobody waited for it */
static int uwp_tick_wait;           /* the main thread waits for the next tick */
static __thread bool uwp_main_self;
unsigned uwp_tick_waits;            /* for the log */

/*
 * A timer of the main loop has been set.  Can the main thread find that out by itself?  Yes, if it wakes up with the next
 * tick anyway, and if it has done that itself: it looks at all timers before it waits.  See qemu_timer_notify_cb().
 */
bool uwp_timer_needless(void);
bool uwp_timer_needless(void)
{
    smp_mb();       /* the timer is set, and then this is read; uwp_timer_done() does it the other way round */
    return uwp_main_self ? uwp_ticks : qatomic_read(&uwp_tick_wait);
}

/* Does this timer come by itself with every tick of the clock?  Returns the time between two ticks in ms, 0 if it does not work. */
static double uwp_timer_every_tick(HANDLE timer)
{
    LARGE_INTEGER freq, a, b, due = { .QuadPart = -10000 };
    bool ok = timer && SetWaitableTimer(timer, &due, 1, NULL, NULL, FALSE) && WaitForSingleObject(timer, 50) == WAIT_OBJECT_0;

    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&a);
    for (int i = 0; ok && i < 10; i++) {
        ok = WaitForSingleObject(timer, 50) == WAIT_OBJECT_0;
    }
    QueryPerformanceCounter(&b);
    return ok ? 100.0 * (b.QuadPart - a.QuadPart) / freq.QuadPart : 0;
}

/* What does it cost to set a timer?  In us. */
static double uwp_timer_cost(HANDLE timer)
{
    LARGE_INTEGER freq, a, b, due = { .QuadPart = -100000 };
    const int n = 20;

    if (!timer) {
        return 0;
    }
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&a);
    for (int i = 0; i < n; i++) {
        due.QuadPart -= 1000;
        SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE);
    }
    QueryPerformanceCounter(&b);
    CancelWaitableTimer(timer);
    return 1e6 * (b.QuadPart - a.QuadPart) / freq.QuadPart / n;
}

static void uwp_timer_init(void)
{
    LARGE_INTEGER freq, a, b, due = { .QuadPart = -10000 };
    int64_t tick = 0, exact = 0;
    const int n = 4;
    HANDLE normal;
    wchar_t off[8];
    wchar_t mode = GetEnvironmentVariableW(L"UWP_TIMER", off, ARRAY_SIZE(off)) == 1 ? off[0] : 0;

    uwp_main_self = true;
    /*
     * For tests, UWP_TIMER=0: no timer, 1: it is set each time, 2: it comes with every tick.
     * getenv() does not see what the program has set after its start.
     */
    if (mode != L'0') {
        /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */
        uwp_timer = CreateWaitableTimerExW(NULL, NULL, 2, TIMER_ALL_ACCESS);
    }
    QueryPerformanceFrequency(&freq);
    for (int i = 0; i < n; i++) {
        QueryPerformanceCounter(&a);
        Sleep(1);
        QueryPerformanceCounter(&b);
        tick += b.QuadPart - a.QuadPart;
        if (uwp_timer) {
            QueryPerformanceCounter(&a);
            if (!SetWaitableTimer(uwp_timer, &due, 0, NULL, NULL, FALSE) ||
                WaitForSingleObject(uwp_timer, 100) != WAIT_OBJECT_0) {
                CloseHandle(uwp_timer);
                uwp_timer = NULL;
            }
            QueryPerformanceCounter(&b);
            exact += b.QuadPart - a.QuadPart;
        }
    }
    if (uwp_timer) {
        fprintf(stderr, "timers: 1 ms takes %.2f ms with the exact timer, %.2f ms without it\n",
                1000.0 * exact / freq.QuadPart / n, 1000.0 * tick / freq.QuadPart / n);
    } else {
        fprintf(stderr, "timers: 1 ms takes %.2f ms, there is no exact timer\n", 1000.0 * tick / freq.QuadPart / n);
    }
    normal = CreateWaitableTimerExW(NULL, NULL, 0, TIMER_ALL_ACCESS);
    fprintf(stderr, "timers: setting the exact timer takes %.1f us, a normal one %.1f us\n", uwp_timer_cost(uwp_timer), uwp_timer_cost(normal));
    if (mode == L'2' || (mode != L'0' && mode != L'1' && (!uwp_timer || exact * 10 > tick * 9))) {
        double most = mode == L'2' ? 4 : 2.6;       /* the tick of the Xbox comes every 2.0 ms */
        double ms = uwp_timer_every_tick(normal);
        const char *kind = "normal";

        uwp_ticks = ms > 0 && ms < most;
        if (uwp_ticks) {
            HANDLE h = uwp_timer;

            uwp_timer = normal;
            normal = h;
        } else if (uwp_timer) {
            fprintf(stderr, "timers: a normal timer comes every %.2f ms\n", ms);
            ms = uwp_timer_every_tick(uwp_timer);
            uwp_ticks = ms > 0 && ms < most;
            kind = "exact";
        }
        uwp_tick_ns = MAX((int64_t)(ms * SCALE_MS), SCALE_MS);
        fprintf(stderr, "timers: a tick comes every %.2f ms (%s timer), %s\n", ms, kind,
                uwp_ticks ? "so no timer has to be set" : "that is not enough");
    }
    if (normal) {
        CloseHandle(normal);
    }
    fflush(stderr);
}

/* Wait for the timer as well.  Returns the time limit for the normal way, which only matters if the timer does not come. */
static int64_t uwp_timer_add(GPollFD *fds, int *n, int64_t timeout)
{
    static bool started;
    int64_t now;
    LARGE_INTEGER due;

    if (!started) {
        started = true;
        uwp_timer_init();
    }
    if (uwp_ticks) {
        if (timeout <= 0 || timeout >= uwp_tick_ns || *n >= MAXIMUM_WAIT_OBJECTS - 1) {
            /*
             * Not too long: a wait ends with the first tick after its time limit, so this is the right tick or the one
             * before it.  Then the next round waits for one more tick.
             */
            uwp_tick_old = true;
            return timeout >= SCALE_MS ? timeout / SCALE_MS * SCALE_MS : timeout;
        }
        if (uwp_tick_old) {
            uwp_tick_old = false;
            WaitForSingleObject(uwp_timer, 0);
        }
        fds[*n].fd = (DWORD_PTR)uwp_timer;
        fds[*n].events = G_IO_IN;
        fds[*n].revents = 0;
        ++*n;
        uwp_tick_waits++;
        qatomic_set(&uwp_tick_wait, 1);
        return uwp_tick_ns + 2 * SCALE_MS;
    }
    if (!uwp_timer || timeout <= 0 || timeout > NANOSECONDS_PER_SECOND || *n >= MAXIMUM_WAIT_OBJECTS - 1) {
        return timeout;
    }
    /* Most rounds of the main loop wait for the same moment as the one before: then the timer is right already. */
    now = get_clock();
    if (uwp_timer_armed <= now || llabs(now + timeout - uwp_timer_armed) > 50 * SCALE_US) {
        due.QuadPart = -MAX(timeout / 100, 1);
        if (!SetWaitableTimer(uwp_timer, &due, 0, NULL, NULL, FALSE)) {
            uwp_timer_armed = 0;
            return timeout;
        }
        uwp_timer_armed = now + timeout;
    }
    fds[*n].fd = (DWORD_PTR)uwp_timer;
    fds[*n].events = G_IO_IN;
    fds[*n].revents = 0;
    ++*n;
    return timeout + 20 * SCALE_MS;
}

/* After the wait: has it come?  Then it has to be set again, even if it was a little early. */
static void uwp_timer_done(const GPollFD *fds, int before, int all)
{
    if (uwp_ticks) {
        if (all > before) {
            /* From now on a virtual CPU has to wake this thread again.  And only after that it looks at the timers. */
            qatomic_xchg(&uwp_tick_wait, 0);
        }
    } else if (all > before && fds[all - 1].revents) {
        uwp_timer_armed = 0;
    }
}

/***********************************************************/
/* Wait objects support */
''', "exact timers")
patch(p, "    g_poll_ret = qemu_poll_ns(poll_fds, n_poll_fds + w->num, poll_timeout_ns);\n",
      "    n_all = n_poll_fds + w->num;\n    poll_timeout_ns = uwp_timer_add(poll_fds, &n_all, poll_timeout_ns);\n"
      "    g_poll_ret = qemu_poll_ns(poll_fds, n_all, poll_timeout_ns);\n    uwp_timer_done(poll_fds, n_poll_fds + w->num, n_all);\n",
      "the wait of the main loop")
patch(p, "    int g_poll_ret, ret, i, n_poll_fds;\n    PollingEntry *pe;\n    WaitObjects *w = &wait_objects;\n",
      "    int g_poll_ret, ret, i, n_poll_fds, n_all;\n    PollingEntry *pe;\n    WaitObjects *w = &wait_objects;\n", "its variables")
patch("qemu-src/system/cpu-timers.c", """    if (!icount_enabled() || type != QEMU_CLOCK_VIRTUAL) {
        qemu_notify_event();
        return;
    }
""", """    if (!icount_enabled() || type != QEMU_CLOCK_VIRTUAL) {
#ifdef _WIN32
        bool uwp_timer_needless(void);      /* in util/main-loop.c, see native/patch_qemu_timer.py */

        if (uwp_timer_needless()) {
            return;
        }
#endif
        qemu_notify_event();
        return;
    }
""", "timers that wake the main thread")
