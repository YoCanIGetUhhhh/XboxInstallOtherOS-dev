"""Windows programs in Linux that draw straight with the graphics card (see x3d/), applied to qemu-src after all other patches."""
import os, shutil

here = os.path.dirname(os.path.abspath(__file__))
R = "qemu-src/"

def patch(path, old, new, what):
    s = open(R + path, encoding="utf-8").read()
    if s.count(old) != 1:
        raise SystemExit("patch_qemu_x3d: could not find %s in %s (found %d)" % (what, path, s.count(old)))
    open(R + path, "w", encoding="utf-8", newline="\n").write(s.replace(old, new, 1))
    print("patch_qemu_x3d: %s OK" % what)

for a, b in (("engine/x3d.c", "target/i386/tcg/system/x3d.c"), ("engine/uwp-x3d.c", "ui/uwp-x3d.c"), ("engine/uwp-x3d.h", "include/ui/uwp-x3d.h"),
             ("proto.h", "include/x3d-proto.h"), ("host.h", "include/x3d-host.h")):
    shutil.copyfile(os.path.join(here, "x3d", a), R + b)

# The instruction that a program calls with
patch("target/i386/tcg/system/meson.build", "  'seg_helper.c',\n", "  'seg_helper.c',\n  'x3d.c',\n", "the list of files")
patch("target/i386/tcg/misc_helper.c", """void helper_cpuid(CPUX86State *env)
{
    uint32_t eax, ebx, ecx, edx;
""", """#ifndef CONFIG_USER_ONLY
void x3d_call(CPUX86State *env, uintptr_t ra);      /* system/x3d.c */
#endif

void helper_cpuid(CPUX86State *env)
{
    uint32_t eax, ebx, ecx, edx;

#ifndef CONFIG_USER_ONLY
    if (unlikely((uint32_t)env->regs[R_EAX] == 0x58334439)) {
        x3d_call(env, GETPC());
    }
#endif
""", "the instruction")

# The thread of the graphics card
f = "hw/display/virtio-gpu.c"
patch(f, "    int64_t poll;               /* when to look for finished work, 0: there is none */\n",
      "    int64_t poll;               /* when to look for finished work, 0: there is none */\n    int64_t x3d;                /* when programs that draw straight have work, 0: they have none */\n", "the time for this work")
patch(f, """    bool begun = false;
    unsigned late = 0;

    gpu_self = true;
""", """    bool begun = false, x3d_last = false;
    unsigned late = 0;

    gpu_self = true;
""", "whose turn it is")
patch(f, """        int64_t now = gpu.poll ? get_clock() : 0;

        if (!gpu.fn && !gpu.ctrl && !gpu.cursor && (!gpu.poll || now < gpu.poll)) {
            int ms = gpu.poll ? MAX(1, (gpu.poll - now) / SCALE_MS) : 0;
""", """        int64_t next = gpu.poll && (!gpu.x3d || gpu.poll < gpu.x3d) ? gpu.poll : gpu.x3d;
        int64_t now = next ? get_clock() : 0;

        if (!gpu.fn && !gpu.ctrl && !gpu.cursor && (!next || now < next)) {
            int ms = next ? MAX(1, (next - now) / SCALE_MS) : 0;
""", "how long it sleeps")
patch(f, """        } else if (gpu.cursor) {
            gpu.cursor = false;
            virtio_gpu_handle_cursor(vdev, g->cursor_vq);
        } else if (gpu.ctrl) {
""", """        } else if (gpu.cursor) {
            gpu.cursor = false;
            virtio_gpu_handle_cursor(vdev, g->cursor_vq);
        } else if (gpu.x3d && now >= gpu.x3d && (!gpu.ctrl || !x3d_last)) {
            /* by turns with the commands of Linux's own driver */
            x3d_last = true;
            gpu.x3d = 0;
            uwp_gpu_in = 2;             /* for the log */
            egl_x3d_step();
        } else if (gpu.ctrl) {
            x3d_last = false;
""", "the work itself")
patch(f, """        } else {
            gpu.poll = 0;
            gpu.look(g);
        }
    }
    return NULL;
}
""", """        } else if (gpu.poll && now >= gpu.poll) {
            gpu.poll = 0;
            gpu.look(g);
        }
    }
    return NULL;
}

/* Programs that draw straight have handed something over, or want to be asked again after this time.  From any thread. */
void gpu_thread_x3d(int ms)
{
    bool locked = bql_locked();
    int64_t at;

    if (ms < 0 || !gpu.on) {
        return;
    }
    if (!locked) {
        bql_lock();
    }
    at = get_clock() + ms * SCALE_MS;
    if (!gpu.x3d || at < gpu.x3d) {
        gpu.x3d = at;
        qemu_cond_signal(&gpu.wake);
    }
    if (!locked) {
        bql_unlock();
    }
}
""", "the way to wake it")
patch(f, "static __thread bool gpu_self;\n", """static __thread bool gpu_self;
void gpu_thread_x3d(int ms);
#ifdef _WIN32
void egl_x3d_step(void);        /* ui/egl-headless.c */
#else
#define egl_x3d_step()          do { } while (0)
#endif
""", "the names")

# When memory is short, Direct3D gives back its reserves: see valve_tick() in patch_qemu_memory.py
patch(f, "        if (!gpu.fn && !gpu.ctrl && !gpu.cursor && (!next || now < next)) {\n",
      "        if (!gpu.fn && !gpu.ctrl && !gpu.cursor && !gpu.trim && (!next || now < next)) {\n", "a request for memory")
patch(f, """        } else if (gpu.cursor) {
            gpu.cursor = false;
            virtio_gpu_handle_cursor(vdev, g->cursor_vq);
        } else if (gpu.x3d && now""", """#ifdef _WIN32
        } else if (gpu.trim) {
            static int shown;
            char before[80], after[80];
            int had;

            gpu.trim = false;
            bql_unlock();
            uwp_memory_text(before, sizeof(before));
            had = uwp_memory_left();
            uwp_d3d_trim();
            if (uwp_memory_left() - had >= 16 || ++shown <= 8) {
                info_report("graphics: gave back what it kept for later, %s, before: %s", uwp_memory_text(after, sizeof(after)), before);
            }
            bql_lock();
#endif
        } else if (gpu.cursor) {
            gpu.cursor = false;
            virtio_gpu_handle_cursor(vdev, g->cursor_vq);
        } else if (gpu.x3d && now""", "the work for it")
patch(f, """/* Programs that draw straight have handed something over, or want to be asked again after this time.  From any thread. */
""", """/* With the lock of all devices */
static void G_GNUC_UNUSED gpu_thread_trim(void)
{
    if (gpu.on) {
        gpu.trim = true;
        qemu_cond_signal(&gpu.wake);
    }
}

/* Programs that draw straight have handed something over, or want to be asked again after this time.  From any thread. */
""", "the way to ask for it")
patch(f, "    int64_t x3d;                /* when programs that draw straight have work, 0: they have none */\n",
      "    int64_t x3d;                /* when programs that draw straight have work, 0: they have none */\n    bool trim;                  /* memory is short */\n", "the flag for it")
patch(f, "static __thread bool gpu_self;\n", """static __thread bool gpu_self;
extern void (*uwp_graphics_trim)(void);     /* hw/virtio/virtio-balloon.c */
void uwp_d3d_trim(void);                    /* native/uwp_d3d.c */
static void gpu_thread_trim(void);
""", "its name")
patch(f, "    gpu.on = true;\n", """    gpu.on = true;
#ifdef _WIN32
    uwp_graphics_trim = gpu_thread_trim;
#endif
""", "who does it")
s = open(R + f, encoding="utf-8").read()
for i in ('#include "system/uwp-memory.h"\n', '#include "qemu/error-report.h"\n'):
    if i not in s:
        s = s.replace('#include "qemu/osdep.h"\n', '#include "qemu/osdep.h"\n' + i, 1)
open(R + f, "w", encoding="utf-8", newline="\n").write(s)

# The picture
f = "ui/egl-headless.c"
patch(f, "extern volatile int uwp_snap_req;\n", '#include "ui/uwp-x3d.h"\nextern volatile int uwp_snap_req;\n', "the names for the screen")
patch(f, """        /* no cursor -> use simple framebuffer blit */
        egl_fb_blit(&edpy->blit_fb, &edpy->guest_fb, edpy->y_0_top);
    }
""", """        /* no cursor -> use simple framebuffer blit */
        egl_fb_blit(&edpy->blit_fb, &edpy->guest_fb, edpy->y_0_top);
    }
    if (uwp_x3d_count()) {
        uwp_x3d_over(&edpy->blit_fb, &edpy->guest_fb, edpy->y_0_top);
    }
""", "the pictures over the desktop")
patch(f, "static const DisplayChangeListenerOps egl_ops = {\n", """/* The graphics thread: the work of the programs that draw straight, and if there is a new picture, the screen as it is now */
static egl_dpy *x3d_screen;

void egl_x3d_step(void)
{
    egl_dpy *edpy = x3d_screen;
    bool news, unlocked = gpu_unlock();
    int ms = uwp_x3d_work(&news);

    if (news && edpy && edpy->guest_fb.texture && edpy->blit_fb.framebuffer && uwp_present_ctx != EGL_NO_CONTEXT) {
        EGLContext pc = eglGetCurrentContext();
        EGLSurface pd = eglGetCurrentSurface(EGL_DRAW), pr = eglGetCurrentSurface(EGL_READ);

        eglMakeCurrent(qemu_egl_display, qemu_uwp_surface(uwp_present_ctx), qemu_uwp_surface(uwp_present_ctx), uwp_present_ctx);
        uwp_fb_keep(&edpy->guest_fb);
        uwp_fb_keep(&edpy->blit_fb);
        egl_fb_blit(&edpy->blit_fb, &edpy->guest_fb, edpy->y_0_top);
        uwp_x3d_over(&edpy->blit_fb, &edpy->guest_fb, edpy->y_0_top);
        uwp_present(&edpy->blit_fb);
        eglMakeCurrent(qemu_egl_display, pd, pr, pc);
    }
    gpu_lock(unlocked);
    gpu_thread_x3d(ms);
}

static const DisplayChangeListenerOps egl_ops = {
""", "the step of the graphics thread")
patch(f, "        register_displaychangelistener(&edpy->dcl);\n", """        register_displaychangelistener(&edpy->dcl);
        if (!x3d_screen) {
            x3d_screen = edpy;
        }
""", "which screen")
f = "ui/egl-helpers.c"
patch(f, "static int uwp_win_failed;\n", """static int uwp_win_failed;
static void *uwp_device;            /* the Direct3D 11 device of the graphics library */

/* The device, if the pictures go straight to the screen */
void *uwp_present_device(void);
void *uwp_present_device(void)
{
    return uwp_win != EGL_NO_SURFACE && !uwp_win_failed ? uwp_device : NULL;
}
""", "the device")
patch(f, "        tex = uwp_d3d_create((void *)d3d);\n", "        uwp_device = (void *)d3d;\n        tex = uwp_d3d_create((void *)d3d);\n", "where the device comes from")
