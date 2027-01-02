#!/usr/bin/env python3
"""calm.py <qemu-src> (after times.py and names.py): fewer pictures while all CPUs are full and nobody uses the virtual PC.

Steam draws a moving picture while it downloads.  On the Xbox that were 45 pictures/s with 47 ms of CPU time each, so two of the three
virtual CPUs only worked for the picture, and the download ran at a third of its speed.  As soon as the window was not to be seen any more,
three to six times as much came from the network, and twice as much was written to the disk.

A program that draws waits until its last picture is finished.  So when the commands for the graphics card wait for a moment after a
picture, every program draws less often and has more time for its work.  That is done only if
  - the virtual CPUs were full in the last seconds.  It goes on until they have clearly less to do, because without the pictures they
    are not full any more;
  - there was no key, no mouse and no gamepad for 3 seconds, any of them ends it at once;
  - there was no sound for 3 seconds, no game that draws straight, and no film (a picture of the video decoder, or more than 6 MB of
    pictures per second from the program).

Off with the environment variable UWP_CALM=0.  For tests, UWP_CALM=50,6: from 50 % on the CPUs count as full, 6 pictures/s.  (On GitHub's
machines the thread that looks at the CPUs only gets its turn when one of them is free, so they never seem to be full there.)
"""
import sys

ROOT = (sys.argv[1] if len(sys.argv) > 1 else "qemu-src") + "/"


def sub(path, pairs):
    s = open(ROOT + path, encoding="utf-8").read()
    for old, new in pairs:
        if s.count(old) != 1:
            sys.exit("calm.py: %s: expected 1 match, found %d for:\n%s" % (path, s.count(old), old))
        s = s.replace(old, new)
    open(ROOT + path, "w", encoding="utf-8", newline="\n").write(s)
    print("calm: %s OK" % path)


# Input
sub("ui/input.c", [("""void qemu_input_event_send_impl(QemuConsole *src, InputEvent *evt)
{
    QemuInputHandlerState *s;
""", """/* See gpu_calm_input() in hw/display/virtio-gpu.c */
void (*uwp_input_seen)(void);

void qemu_input_event_send_impl(QemuConsole *src, InputEvent *evt)
{
    QemuInputHandlerState *s;

    if (uwp_input_seen) {
        uwp_input_seen();
    }
""")])
sub("hw/virtio/virtio-gamepad.c", [("""static void pad_send(VirtIOGamepad *pad, unsigned type, unsigned code, int value)
{
""", """extern void (*uwp_input_seen)(void);

static void pad_send(VirtIOGamepad *pad, unsigned type, unsigned code, int value)
{
    if (uwp_input_seen) {
        uwp_input_seen();
    }
""")])

# How full are the virtual CPUs?
sub("target/i386/tcg/system/excp_helper.c", [("""                now.n[what]++;
                waiting += what == CPU_TIME_LOCK;
""", """                now.n[what]++;
                cpus++;
                full += what != CPU_TIME_IDLE;
                waiting += what == CPU_TIME_LOCK;
"""), ("""        now.steps++;
        now.main += uwp_main_busy != 0;
""", """        now.steps++;
        if (cpus) {
            /* 15 looks a second, so this is about the last two seconds; for gpu_calm_picture() */
            full_mean += (100.0f * full / cpus - full_mean) / 30;
            qatomic_set(&uwp_cpus_full, (int)full_mean);
        }
        now.main += uwp_main_busy != 0;
"""), ("""        unsigned waiting = 0, gpu;
""", """        unsigned waiting = 0, gpu, cpus = 0, full = 0;
"""), ("""static void *cpu_times_thread(void *opaque)
{
""", """/* In hw/display/virtio-gpu.c */
extern int uwp_cpus_full;
extern unsigned uwp_calm_n;
extern int64_t uwp_calm_ns;

static void *cpu_times_thread(void *opaque)
{
    float full_mean = 0;
"""), ("""    if (e != early) {
        fprintf(stderr, "screen: %u pictures came before""", """    {
        extern unsigned uwp_calm_n;
        extern int64_t uwp_calm_ns;
        static unsigned calm;
        static int64_t calm_ns;
        unsigned n = uwp_calm_n;
        int64_t ns = uwp_calm_ns;

        if (n != calm) {
            fprintf(stderr, "calm: the CPUs were full and nobody used the virtual PC, so Linux had to wait after %u pictures, %.1f s in all\\n",
                    n - calm, (ns - calm_ns) / 1e9);
            fflush(stderr);
        }
        calm = n;
        calm_ns = ns;
    }
    if (e != early) {
        fprintf(stderr, "screen: %u pictures came before""")])

# The commands for the graphics card
sub("hw/display/virtio-gpu.c", [("""static void *gpu_thread_run(void *opaque)
{
""", """/*
 * Fewer pictures while all CPUs are full and nobody uses the virtual PC: see native/tcg/calm.py
 */
#define CALM_QUIET      (3 * NANOSECONDS_PER_SECOND)
#define CALM_FILM       (6 * MiB)                       /* pictures from a program in a second */

int uwp_cpus_full;              /* per cent, see cpu_times_thread() */
unsigned uwp_calm_n;            /* for the log */
int64_t uwp_calm_ns;
extern void (*uwp_input_seen)(void);
#ifdef _WIN32
extern struct uwp_gl_moved {
    unsigned n;
    unsigned long long bytes, us;
} uwp_gl_moved[3];              /* see native/patch_virgl_for_angle.py */
extern unsigned uwp_films;      /* see native/video/uwp_video.c */
#else
static struct uwp_gl_moved {
    unsigned n;
    unsigned long long bytes, us;
} uwp_gl_moved[3];
static unsigned uwp_films;
#endif
extern int64_t uwp_sound_last;  /* see native/qemu_sound.c */

static struct {
    bool off, on;
    int full;                   /* from so many per cent on */
    int64_t step;               /* from one picture to the next */
    int64_t since, until;       /* the commands wait, until: 0 if not */
    int64_t input, game, film;  /* the last one */
} calm;

/* A key, the mouse or the gamepad. With the lock of all devices. */
static void gpu_calm_input(void)
{
    calm.input = get_clock();
    if (calm.until) {
        qemu_cond_signal(&gpu.wake);
    }
}

/* After each picture */
static void gpu_calm_picture(void)
{
    static int64_t looked;
    static unsigned long long moved;
    static unsigned films;
    int64_t now, last;
    int full;

    if (calm.off) {
        return;
    }
    now = get_clock();
    if (uwp_films != films) {
        films = uwp_films;
        calm.film = now;
    }
    if (now - looked >= NANOSECONDS_PER_SECOND) {
        unsigned long long m = uwp_gl_moved[1].bytes;

        if (m - moved > CALM_FILM * (double)(now - looked) / NANOSECONDS_PER_SECOND) {
            calm.film = now;
        }
        moved = m;
        looked = now;
    }
    full = qatomic_read(&uwp_cpus_full);
    if (full >= calm.full) {
        calm.on = true;
    } else if (full * 7 < calm.full * 4) {
        calm.on = false;
    }
    last = MAX(MAX(calm.input, calm.game), MAX(calm.film, qatomic_read(&uwp_sound_last)));
    if (calm.on && now - last >= CALM_QUIET) {
        calm.since = now;
        calm.until = now + calm.step;
    }
}

static void gpu_calm_init(void)
{
    char v[16] = "";
#ifdef _WIN32
    DWORD n = GetEnvironmentVariableA("UWP_CALM", v, sizeof(v));

    if (!n || n >= sizeof(v)) {
        v[0] = 0;
    }
#else
    g_strlcpy(v, getenv("UWP_CALM") ?: "", sizeof(v));
#endif
    calm.full = 88;
    calm.step = NANOSECONDS_PER_SECOND / 15;
    if (v[0]) {
        const char *rate = strchr(v, ',');
        int full = atoi(v), n = rate ? atoi(rate + 1) : 0;

        calm.off = !full;
        calm.full = full > 1 ? full : calm.full;
        calm.step = n > 0 ? NANOSECONDS_PER_SECOND / n : calm.step;
    }
    uwp_input_seen = gpu_calm_input;
}

static void *gpu_thread_run(void *opaque)
{
"""), ("""        int64_t next = gpu.poll && (!gpu.x3d || gpu.poll < gpu.x3d) ? gpu.poll : gpu.x3d;
        int64_t now = next ? get_clock() : 0;

        if (!gpu.fn && !gpu.ctrl && !gpu.cursor && !gpu.trim && (!next || now < next)) {
""", """        int64_t next = gpu.poll && (!gpu.x3d || gpu.poll < gpu.x3d) ? gpu.poll : gpu.x3d;
        int64_t now;
        bool ctrl = gpu.ctrl;

        if (calm.until) {
            now = get_clock();
            if (now >= calm.until || calm.input > calm.since) {
                uwp_calm_n++;
                uwp_calm_ns += now - calm.since;
                calm.until = 0;
            } else {
                ctrl = false;
                next = next && next < calm.until ? next : calm.until;
            }
        }
        now = next ? get_clock() : 0;
        if (!gpu.fn && !ctrl && !gpu.cursor && !gpu.trim && (!next || now < next)) {
"""), ("""            if (uwp_present_late && !gpu.fn && !gpu.ctrl) {
                uwp_present_rest();
""", """            if (uwp_present_late && !gpu.fn && (!gpu.ctrl || calm.until)) {
                uwp_present_rest();
"""), ("""        } else if (gpu.x3d && now >= gpu.x3d && (!gpu.ctrl || !x3d_last)) {
""", """        } else if (gpu.x3d && now >= gpu.x3d && (!ctrl || !x3d_last)) {
"""), ("""            uwp_gpu_in = 2;             /* for the log */
            egl_x3d_step();
        } else if (gpu.ctrl) {
""", """            uwp_gpu_in = 2;             /* for the log */
            calm.game = now;
            egl_x3d_step();
        } else if (ctrl) {
"""), ("""    bql_lock();
    for (;;) {
        int64_t next = """, """    bql_lock();
    gpu_calm_init();
    for (;;) {
        int64_t next = """), ("""        /* process command */
        vgc->process_cmd(g, cmd);
""", """        /* process command */
        vgc->process_cmd(g, cmd);
        picture = cmd->cmd_hdr.type == VIRTIO_GPU_CMD_RESOURCE_FLUSH;
"""), ("""    struct virtio_gpu_ctrl_command *cmd;
    VirtIOGPUClass *vgc = VIRTIO_GPU_GET_CLASS(g);

    if (g->processing_cmdq) {
""", """    struct virtio_gpu_ctrl_command *cmd;
    VirtIOGPUClass *vgc = VIRTIO_GPU_GET_CLASS(g);
    bool picture;

    if (g->processing_cmdq) {
"""), ("""    if (gpu.on && !gpu_self) {
        gpu_thread_commands();
        return;
    }
    g->processing_cmdq = true;
""", """    if (gpu.on && !gpu_self) {
        gpu_thread_commands();
        return;
    }
    if (calm.until) {
        /* also when it only looks for finished work in the meantime */
        gpu.ctrl = true;
        return;
    }
    g->processing_cmdq = true;
""")])
p = "hw/display/virtio-gpu.c"
s = open(ROOT + p, encoding="utf-8").read()
i = s.index("void virtio_gpu_process_cmdq(VirtIOGPU *g)\n{\n")
a = """        } else {
            g_free(cmd);
        }
    }
    g->processing_cmdq = false;
"""
j = s.index(a, i)
if s.count(a) != 1:
    sys.exit("calm.py: the end of virtio_gpu_process_cmdq() not found")
s = s[:j] + """        } else {
            g_free(cmd);
        }
        if (picture && gpu.on) {
            gpu_calm_picture();
            if (calm.until) {
                gpu.ctrl = true;        /* go on later */
                break;
            }
        }
    }
    g->processing_cmdq = false;
""" + s[j + len(a):]
if '#include "qemu/units.h"\n' not in s:
    s = s.replace('#include "qemu/osdep.h"\n', '#include "qemu/osdep.h"\n#include "qemu/units.h"\n', 1)
open(ROOT + p, "w", encoding="utf-8", newline="\n").write(s)
print("calm: the end of a picture OK")
