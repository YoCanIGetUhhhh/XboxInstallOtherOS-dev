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
     And if a connection was refused, Windows says so in a place where QEMU did not look, so a program in the guest waited
     for minutes.  Now it knows at once (the other half of this is send() in uwp_shim.c).
  6. Windows: in every round, thousands of times per second, the main thread went through all of them and asked Windows for
     news (on the Xbox that took up to two thirds of its time).  But most rounds are for a timer of the guest.  Windows
     tells it with an event when there is something, so now the network is left out of a round unless that event has come,
     the guest has sent something, the last time was not quiet, or a timer of the network is due.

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
static bool uwp_net_touched = true; /* the guest has sent something, or the network library calls */
static bool uwp_net_quiet;          /* the last time there was nothing */
static int uwp_net_reason;          /* why it is part of this round: 1 news, 2 there was more, 3 touched, 4 sending, 5 time */
static bool uwp_net_full;           /* the network is part of this round */
static int uwp_net_sending;         /* ms: something waits until Windows has room for it, or for a new connection */
static int64_t uwp_net_until;       /* when it is part of a round again in any case */
static uint64_t uwp_net_interest;   /* a hash of what the last look was for */
static int uwp_net_found = 1;       /* its result */
/* For the log: rounds of the main loop, those with the network and why, looks and how long they took, connections */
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

/* For net/slirp.c */
void uwp_net_touch(void);
void uwp_net_touch(void)
{
    uwp_net_touched = true;
}

/* At the start of a round: can the network be left out?  Then the round may take @timeout ms at the most. */
bool uwp_net_skip(uint32_t *timeout);
bool uwp_net_skip(uint32_t *timeout)
{
    int64_t now = get_clock();
    int why = !uwp_net_event || uwp_net_news ? 1 : uwp_net_touched ? 3 : !uwp_net_quiet ? 2 :
              now >= uwp_net_until ? (uwp_net_sending ? 4 : 5) : 0;

    if (!why) {
        if (uwp_net_until != INT64_MAX) {
            *timeout = MIN(*timeout, (uwp_net_until - now) / SCALE_MS + 1);
        }
        return true;
    }
    uwp_net_reason = why;
    uwp_net_why[why]++;
    uwp_net_touched = false;
    return false;
}

/* It is part of this round, and wants to be again after @timeout ms.  Once in a while it is in any case. */
void uwp_net_filled(uint32_t timeout, unsigned connections);
void uwp_net_filled(uint32_t timeout, unsigned connections)
{
    uwp_net_full = true;
    uwp_net_until = !connections && timeout == UINT32_MAX ? INT64_MAX : get_clock() + MIN(timeout, 50) * SCALE_MS;
}

/* Returns the number of sockets, and a hash of what QEMU wants to know about them */
static unsigned uwp_net_fill(GArray *pollfds, uint64_t *interest)
{
    uint64_t h = pollfds->len;

    uwp_rd.n = uwp_wr.n = uwp_ex.n = 0;
    if (!uwp_net_full) {
        return 0;
    }
    uwp_net_sending = 0;
    for (int i = 0; i < pollfds->len; i++) {
        GPollFD *p = &g_array_index(pollfds, GPollFD, i);
        SOCKET s = (SOCKET)p->fd;

        if ((p->events & G_IO_IN) && uwp_rd.n < UWP_SOCKETS) {
            uwp_rd.s[uwp_rd.n++] = s;
        }
        if ((p->events & G_IO_OUT) && uwp_wr.n < UWP_SOCKETS) {
            uwp_wr.s[uwp_wr.n++] = s;
            /*
             * Windows has no event for "there is room for more" if the last piece was only sent in part, so it is asked
             * every ms.  Without G_IO_IN it is nearly always a new connection.  That has an event, and it can take long.
             */
            uwp_net_sending = (p->events & G_IO_IN) || uwp_net_sending == 1 ? 1 : 10;
        }
        /* This is also where Windows says that a new connection was refused. */
        if ((p->events & G_IO_PRI || (p->events & (G_IO_OUT | G_IO_IN)) == G_IO_OUT) && uwp_ex.n < UWP_SOCKETS) {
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

/* What the last look has found */
static void uwp_net_results(GArray *pollfds)
{
    for (int i = 0; i < pollfds->len; i++) {
        GPollFD *p = &g_array_index(pollfds, GPollFD, i);
        SOCKET s = (SOCKET)p->fd;
        int revents = 0;

        if (uwp_rd.n && FD_ISSET(s, (fd_set *)&uwp_rd)) {
            revents |= G_IO_IN;
        }
        if (uwp_wr.n && FD_ISSET(s, (fd_set *)&uwp_wr)) {
            revents |= G_IO_OUT;
        }
        if (uwp_ex.n && FD_ISSET(s, (fd_set *)&uwp_ex)) {
            /* A new connection that was refused is ready, too: then the network library asks for the reason. */
            revents |= p->events & G_IO_PRI ? G_IO_PRI : G_IO_OUT;
        }
        p->revents = revents & p->events;
    }
}

static int uwp_net_look(void)
{
    static const struct timeval tv0;
    int64_t now = get_clock();

    uwp_net_news = false;           /* before the look, so that nothing is missed */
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
patch(LOOP, """static void pollfds_poll(GArray *pollfds, int nfds, fd_set *rfds,
""", """static void G_GNUC_UNUSED pollfds_poll(GArray *pollfds, int nfds, fd_set *rfds,
""", "network connections, not used")
patch(LOOP, """    static struct timeval tv0;
    fd_set rfds, wfds, xfds;
    int nfds;

    g_main_context_acquire(context);
""", """    unsigned nfds;
    uint64_t interest = 0;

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
    if (uwp_net_full) {
        /* A new wish: there can be news that Windows has told already, when QEMU did not want to know it. */
        bool changed = interest != uwp_net_interest;

        uwp_net_full = false;
        uwp_net_interest = interest;
        if (!nfds) {
            uwp_net_news = false;
            uwp_net_found = 0;
        } else if (uwp_net_reason != 3 || uwp_net_news || uwp_net_found || uwp_net_sending || changed) {
            select_ret = uwp_net_look();
        }
        uwp_net_quiet = !select_ret;
        if (select_ret) {
            poll_timeout_ns = 0;
        } else if (uwp_net_sending) {
            uwp_net_until = MIN(uwp_net_until, get_clock() + uwp_net_sending * SCALE_MS);
            poll_timeout_ns = qemu_soonest_timeout(poll_timeout_ns, uwp_net_sending * SCALE_MS);
        } else if (nfds) {
            poll_timeout_ns = qemu_soonest_timeout(poll_timeout_ns, 50 * SCALE_MS);
        }
    }

""" + s[j + len(a):k] + b + """    if (select_ret > 0) {
        uwp_net_results(gpollfds);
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
patch("net/slirp.c", """    switch (poll->state) {
    case MAIN_LOOP_POLL_FILL:
""", """#ifdef _WIN32
    /* See native/patch_qemu_mainloop.py */
    if (poll->state == MAIN_LOOP_POLL_FILL) {
        s->left_out = uwp_net_skip(&poll->timeout);
    }
    if (s->left_out) {
        return;
    }
#endif
    switch (poll->state) {
    case MAIN_LOOP_POLL_FILL:
""", "rounds without the network")
s = open(root + "net/slirp.c", encoding="utf-8").read()
i = s.index("\nstatic void net_slirp_poll_notify(")
j = s.index("        break;\n", i)
s = s[:j] + """#ifdef _WIN32
        uwp_net_filled(poll->timeout, poll->pollfds->len);
#endif
""" + s[j:]
a = "    slirp_input(s->slirp, buf, size);\n"
if s.count(a) != 1:
    raise SystemExit("patch_qemu_mainloop: slirp_input: found %d" % s.count(a))
s = s.replace(a, a + "#ifdef _WIN32\n    uwp_net_touch();\n#endif\n")
a = "static void net_slirp_notify(void *opaque)\n{\n"
if s.count(a) != 1:
    raise SystemExit("patch_qemu_mainloop: net_slirp_notify: found %d" % s.count(a))
s = s.replace(a, a + "#ifdef _WIN32\n    uwp_net_touch();\n#endif\n")
a = "typedef struct SlirpState {\n    NetClientState nc;\n"
if s.count(a) != 1:
    raise SystemExit("patch_qemu_mainloop: SlirpState: found %d" % s.count(a))
s = s.replace(a, """#ifdef _WIN32
/* In util/main-loop.c, see native/patch_qemu_mainloop.py */
bool uwp_net_skip(uint32_t *timeout);
void uwp_net_filled(uint32_t timeout, unsigned connections);
void uwp_net_touch(void);
#endif

""" + a + "    bool left_out;                  /* the network is not part of this round of the main loop */\n")
open(root + "net/slirp.c", "w", encoding="utf-8", newline="\n").write(s)
print("patch_qemu_mainloop: rounds without the network, calls OK")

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
