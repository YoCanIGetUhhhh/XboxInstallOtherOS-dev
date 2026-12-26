"""Less waiting for the main thread.  Run this after patch_qemu_gpu.py and patch_qemu_timer.py (all engines).

The virtual CPUs need QEMU's big lock for every interrupt, every timer and every access to a device.  In a log from the
Xbox half of the time that they waited for this lock, the main thread had it while it looked for something to do.

  1. Windows: the main thread asked for news on all network connections with the lock held.  Now it does that without it.
     It has to happen after the preparation of the wait: from then on, everything that changes meanwhile wakes the main
     thread again.
  2. Windows: the two event loops asked the same with an empty list, each time.
  3. Graphics: a browser has thousands of textures and buffers, and for each command QEMU went through the list of all of
     them.  Now there is a table.
  4. Graphics: the commands of a program are copied without the lock.
  5. Windows: an fd_set has room for 64 sockets, and FD_SET forgets the rest without a word.  The virtual network has one
     for each connection and for each question to the name server, so from the 65th on some never got an answer: a browser
     or Steam has more.  Now there is room for 4096.
  6. Windows: the main thread asked for news on all of them in every round, thousands of times per second (on the Xbox
     that took up to two thirds of its time).  But Windows tells it with an event, so now it only asks if that has come,
     if QEMU waits for something else than before, or if the last question had an answer.

usage: python3 patch_qemu_mainloop.py [folder with the QEMU sources, normally qemu-src]
"""
import re
import sys

root = (sys.argv[1] if len(sys.argv) > 1 else "qemu-src") + "/"
if not open(root + "VERSION").read().startswith("10.0"):
    print("patch_qemu_mainloop: only for QEMU 10.0, nothing changed")
    sys.exit(0)


def patch(path, old, new, what):
    s = open(root + path, encoding="utf-8").read()
    if s.count(old) != 1:
        raise SystemExit("patch_qemu_mainloop: found %d matches in %s for %s" % (s.count(old), path, what))
    open(root + path, "w", encoding="utf-8", newline="\n").write(s.replace(old, new))
    print("patch_qemu_mainloop: %s OK" % what)


LOOP = "util/main-loop.c"
patch(LOOP, """static int pollfds_fill(GArray *pollfds, fd_set *rfds, fd_set *wfds,
                        fd_set *xfds)
{
""", """/*
 * UWP: the connections of the virtual network, see native/patch_qemu_mainloop.py.
 * Only the main thread uses all this.
 */
#define UWP_SOCKETS 4096
typedef struct UwpSockets {         /* an fd_set of Winsock for more than 64 sockets */
    u_int n;
    SOCKET s[UWP_SOCKETS];
} UwpSockets;

static UwpSockets uwp_rd, uwp_wr, uwp_ex;
static HANDLE uwp_net_event;
static bool uwp_net_news = true;    /* the event has come since the last look */
static uint64_t uwp_net_interest;   /* a hash of what the last look was for */
static int uwp_net_found = 1;       /* its result */
static int64_t uwp_net_last;        /* its time */
/* For the log: rounds of the main loop, looks at the network and how long they took, connections */
unsigned uwp_loop_rounds, uwp_net_looks, uwp_net_count, uwp_net_most, uwp_net_why[6];
int64_t uwp_net_ns;

static void uwp_net_has_news(void *opaque)
{
    uwp_net_news = true;
}

static void uwp_net_event_init(void)
{
    uwp_net_event = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (uwp_net_event && qemu_add_wait_object(uwp_net_event, uwp_net_has_news, NULL)) {
        CloseHandle(uwp_net_event);
        uwp_net_event = NULL;
    }
}

/* Windows sets this event if there is news on a connection of the virtual network: see net/slirp.c */
void *uwp_net_event_handle(void);
void *uwp_net_event_handle(void)
{
    return uwp_net_event;
}

/* Returns the number of sockets, and a hash of what QEMU wants to know about them */
static unsigned uwp_net_fill(GArray *pollfds, uint64_t *interest)
{
    uint64_t h = pollfds->len;

    uwp_rd.n = uwp_wr.n = uwp_ex.n = 0;
    for (int i = 0; i < pollfds->len; i++) {
        GPollFD *p = &g_array_index(pollfds, GPollFD, i);
        SOCKET s = (SOCKET)p->fd;

        if ((p->events & G_IO_IN) && uwp_rd.n < UWP_SOCKETS) {
            uwp_rd.s[uwp_rd.n++] = s;
        }
        if ((p->events & G_IO_OUT) && uwp_wr.n < UWP_SOCKETS) {
            uwp_wr.s[uwp_wr.n++] = s;
        }
        if ((p->events & G_IO_PRI) && uwp_ex.n < UWP_SOCKETS) {
            uwp_ex.s[uwp_ex.n++] = s;
        }
        h = (h ^ ((uint64_t)s << 8 | (p->events & 255))) * 0x9e3779b97f4a7c15ull;
        h ^= h >> 29;
    }
    *interest = h;
    uwp_net_count = pollfds->len;
    uwp_net_most = MAX(uwp_net_most, uwp_net_count);
    return uwp_rd.n + uwp_wr.n + uwp_ex.n;
}

/*
 * Is there a reason to ask Windows?  1: it has news (the event), 2: there was something the last time, 3: QEMU waits for
 * something else than before, 4: something waits to be sent (Windows has no event for "there is room for more" if the
 * last piece was only sent in part), 5: some time has passed, in case an event got lost, 0: no.
 */
static int uwp_net_reason(uint64_t interest, int64_t now)
{
    int64_t since = now - uwp_net_last;

    return !uwp_net_event || uwp_net_news ? 1 : uwp_net_found ? 2 : interest != uwp_net_interest ? 3 :
           uwp_wr.n && since > SCALE_MS ? 4 : since > 20 * SCALE_MS ? 5 : 0;
}

static int uwp_net_look(uint64_t interest, int64_t now)
{
    static const struct timeval tv0;

    uwp_net_news = false;           /* before the look, so that nothing is missed */
    uwp_net_interest = interest;
    uwp_net_last = now;
    uwp_net_found = select(0, uwp_rd.n ? (fd_set *)&uwp_rd : NULL, uwp_wr.n ? (fd_set *)&uwp_wr : NULL,
                           uwp_ex.n ? (fd_set *)&uwp_ex : NULL, &tv0);
    uwp_net_looks++;
    uwp_net_ns += get_clock() - now;
    return uwp_net_found;
}

static int G_GNUC_UNUSED pollfds_fill(GArray *pollfds, fd_set *rfds, fd_set *wfds,
                        fd_set *xfds)
{
""", "network connections, more than 64")
patch(LOOP, """    static struct timeval tv0;
    fd_set rfds, wfds, xfds;
    int nfds;

    g_main_context_acquire(context);
""", """    unsigned nfds;
    uint64_t interest;

    uwp_loop_rounds++;
    g_main_context_acquire(context);
""", "network connections, variables")
patch(LOOP, """    FD_ZERO(&rfds);
    FD_ZERO(&wfds);
    FD_ZERO(&xfds);
    nfds = pollfds_fill(gpollfds, &rfds, &wfds, &xfds);
    if (nfds >= 0) {
        select_ret = select(nfds + 1, &rfds, &wfds, &xfds, &tv0);
        if (select_ret != 0) {
            timeout = 0;
        }
        if (select_ret > 0) {
            pollfds_poll(gpollfds, nfds, &rfds, &wfds, &xfds);
        }
    }

    g_main_context_prepare(context, &max_priority);
""", """    nfds = uwp_net_fill(gpollfds, &interest);

    g_main_context_prepare(context, &max_priority);
""", "network connections, before")
s = open(root + LOOP, encoding="utf-8").read()
i = s.index("    poll_timeout_ns = qemu_soonest_timeout(poll_timeout_ns, timeout);\n")
a = """    replay_mutex_unlock();

"""
b = """    replay_mutex_lock();

    bql_lock();
"""
j = s.index(a, i)
k = s.index(b, j)
s = s[:j] + a + """    /* Without the lock: see native/patch_qemu_mainloop.py */
    if (nfds) {
        int64_t now = get_clock();
        int reason = uwp_net_reason(interest, now);

        if (reason) {
            uwp_net_why[reason]++;
            select_ret = uwp_net_look(interest, now);
        }
        poll_timeout_ns = select_ret ? 0 : qemu_soonest_timeout(poll_timeout_ns, (uwp_wr.n ? 5 : 100) * SCALE_MS);
    }

""" + s[j + len(a):k] + b + """    if (select_ret > 0) {
        pollfds_poll(gpollfds, 0, (fd_set *)&uwp_rd, (fd_set *)&uwp_wr, (fd_set *)&uwp_ex);
    }
""" + s[k + len(b):]
open(root + LOOP, "w", encoding="utf-8", newline="\n").write(s)
print("patch_qemu_mainloop: network connections OK")
s = open(root + LOOP, encoding="utf-8").read()
a = "int qemu_init_main_loop(Error **errp)\n{\n"
if s.count(a) != 1:
    raise SystemExit("patch_qemu_mainloop: qemu_init_main_loop")
s = s.replace(a, "#ifdef _WIN32\nstatic void uwp_net_event_init(void);\n#endif\n\n" + a)
i = s.index(a)
c = "    qemu_aio_context = aio_context_new(errp);\n    if (!qemu_aio_context) {\n        return -EMFILE;\n    }\n"
if s.count(c, i) != 1:
    raise SystemExit("patch_qemu_mainloop: aio_context_new")
j = s.index(c, i) + len(c)
s = s[:j] + "#ifdef _WIN32\n    uwp_net_event_init();\n#endif\n" + s[j:]
open(root + LOOP, "w", encoding="utf-8", newline="\n").write(s)
print("patch_qemu_mainloop: the event OK")
patch("net/slirp.c", """    AioContext *ctxt = qemu_get_aio_context();

    if (WSAEventSelect(fd, event_notifier_get_handle(&ctxt->notifier),
""", """    AioContext *ctxt = qemu_get_aio_context();
    HANDLE uwp_net_event_handle(void);
    HANDLE event = uwp_net_event_handle();

    if (WSAEventSelect(fd, event ? event : event_notifier_get_handle(&ctxt->notifier),
""", "the event of the connections")

AIO = "util/aio-win32.c"
patch(AIO, """    bool have_select_revents = false;
    fd_set rfds, wfds;

    /*
     * We have to walk""", """    bool have_select_revents = false, any = false;
    fd_set rfds, wfds;

    /*
     * We have to walk""", "event loops, variable")
patch(AIO, """        if (node->io_read) {
            FD_SET ((SOCKET)node->pfd.fd, &rfds);
        }
        if (node->io_write) {
            FD_SET ((SOCKET)node->pfd.fd, &wfds);
        }
    }

    if (select(0, &rfds, &wfds, NULL, &tv0) > 0) {
""", """        if (node->io_read) {
            FD_SET ((SOCKET)node->pfd.fd, &rfds);
            any = true;
        }
        if (node->io_write) {
            FD_SET ((SOCKET)node->pfd.fd, &wfds);
            any = true;
        }
    }

    if (any && select(0, &rfds, &wfds, NULL, &tv0) > 0) {
""", "event loops")

HEAD = "include/hw/virtio/virtio-gpu.h"
patch(HEAD, """    QTAILQ_ENTRY(virtio_gpu_simple_resource) next;
};
""", """    QTAILQ_ENTRY(virtio_gpu_simple_resource) next;
    struct virtio_gpu_simple_resource *table_next;
};
""", "link in the table")
patch(HEAD, """    QTAILQ_HEAD(, virtio_gpu_simple_resource) reslist;
""", """    QTAILQ_HEAD(, virtio_gpu_simple_resource) reslist;
#define VIRTIO_GPU_TABLE 4096
    struct virtio_gpu_simple_resource *restable[VIRTIO_GPU_TABLE];
""", "table of graphics resources")
patch(HEAD, """/* virtio-gpu.c */
""", """/* All changes of the list go through these two, for the table: see native/patch_qemu_mainloop.py */
static inline void virtio_gpu_reslist_add(VirtIOGPU *g, struct virtio_gpu_simple_resource *res)
{
    struct virtio_gpu_simple_resource **p = &g->restable[res->resource_id % VIRTIO_GPU_TABLE];

    QTAILQ_INSERT_HEAD(&g->reslist, res, next);
    res->table_next = *p;
    *p = res;
}

static inline void virtio_gpu_reslist_remove(VirtIOGPU *g, struct virtio_gpu_simple_resource *res)
{
    struct virtio_gpu_simple_resource **p = &g->restable[res->resource_id % VIRTIO_GPU_TABLE];

    QTAILQ_REMOVE(&g->reslist, res, next);
    while (*p != res) {
        p = &(*p)->table_next;
    }
    *p = res->table_next;
}

/* virtio-gpu.c */
""", "changes of the table")
patch("hw/display/virtio-gpu.c", """    QTAILQ_FOREACH(res, &g->reslist, next) {
        if (res->resource_id == resource_id) {
            return res;
        }
    }
    return NULL;
""", """    for (res = g->restable[resource_id % VIRTIO_GPU_TABLE]; res; res = res->table_next) {
        if (res->resource_id == resource_id) {
            return res;
        }
    }
    return NULL;
""", "search in the table")
for f, adds, removes in (("virtio-gpu.c", 3, 1), ("virtio-gpu-virgl.c", 3, 1), ("virtio-gpu-rutabaga.c", 3, 1)):
    p = root + "hw/display/" + f
    s = open(p, encoding="utf-8").read()
    s, n = re.subn(r"QTAILQ_INSERT_HEAD\(&g->reslist, ([^,]+), next\);", r"virtio_gpu_reslist_add(g, \1);", s)
    s, m = re.subn(r"QTAILQ_REMOVE\(&g->reslist, ([^,]+), next\);", r"virtio_gpu_reslist_remove(g, \1);", s)
    if (n, m) != (adds, removes):
        raise SystemExit("patch_qemu_mainloop: %s: found %d and %d changes of the list" % (f, n, m))
    open(p, "w", encoding="utf-8", newline="\n").write(s)
    print("patch_qemu_mainloop: %s OK" % f)

VIRGL = "hw/display/virtio-gpu-virgl.c"
s = open(root + VIRGL, encoding="utf-8").read()
i = s.index("static void virgl_cmd_submit_3d(")
j = s.index("\n}\n", i)
f = s[i:j]
for old, new in (("""    void *buf;
    size_t s;
""", """    void *buf;
    size_t s;
    bool unlocked;
"""), ("""    buf = g_malloc(cs.size);
    s = iov_to_buf(cmd->elem.out_sg, cmd->elem.out_num,
                   sizeof(cs), buf, cs.size);
    if (s != cs.size) {
""", """    unlocked = gpu_unlock();
    buf = g_malloc(cs.size);
    s = iov_to_buf(cmd->elem.out_sg, cmd->elem.out_num,
                   sizeof(cs), buf, cs.size);
    if (s != cs.size) {
"""), ("""out:
    g_free(buf);
""", """out:
    g_free(buf);
    gpu_lock(unlocked);
""")):
    if f.count(old.rstrip("\n")) != 1:
        raise SystemExit("patch_qemu_mainloop: virgl_cmd_submit_3d: found %d matches for:\n%s" % (f.count(old), old))
    f = f.replace(old.rstrip("\n"), new.rstrip("\n"))
s = s[:i] + f + s[j:]
open(root + VIRGL, "w", encoding="utf-8", newline="\n").write(s)
print("patch_qemu_mainloop: commands of a program OK")
