/*
 * Windows programs in Linux that draw straight with the graphics card of the console: their pictures over the desktop.
 *
 * The desktop comes from virglrenderer as a texture, as always.  A program that draws straight fills its window with one certain
 * colour (X3D_KEY), and wherever the desktop has this colour, its picture is put.  So menus and other windows in front of it are
 * right without any further knowledge.  All of this runs in the thread of the graphics card.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "qemu/osdep.h"
#include "qemu/timer.h"
#include <math.h>
#include "qemu/error-report.h"
#include "system/uwp-memory.h"
#include "ui/egl-helpers.h"
#include "ui/uwp-x3d.h"
#include "x3d-proto.h"
#include "x3d-host.h"

#ifndef EGL_D3D11_TEXTURE_ANGLE
#define EGL_D3D11_TEXTURE_ANGLE 0x3484
#endif

/* In native/uwp_x3d.c */
const struct X3DHost *uwp_x3d_loaded(void);
void uwp_x3d_say(const char *text);
void uwp_x3d_kick(void);
void *uwp_x3d_possible(void);
void *uwp_present_device(void);             /* ui/egl-helpers.c */

typedef void *(EGLAPIENTRY *ImageNew)(EGLDisplay, EGLContext, EGLenum, void *, const EGLint *);
typedef EGLBoolean (EGLAPIENTRY *ImageFree)(EGLDisplay, void *);
typedef void (EGLAPIENTRY *ImageUse)(GLenum, void *);
static ImageNew image_new;
static ImageFree image_free;
static ImageUse image_use;

static EGLContext own = EGL_NO_CONTEXT;     /* a context of its own: nobody has to put anything back */
static bool failed;
static GLuint prog, vao, fbo;
static GLint u_size, u_part, u_area, u_from, u_key, u_flip, u_full;

/* The textures of x3d.dll, as the graphics library knows them */
static struct Known {
    uint32_t serial;
    unsigned used;
    GLuint tex;
    void *image;
} known[16];
static unsigned turn;
unsigned uwp_x3d_shown;                     /* pictures that came over the desktop, for the log */

/*
 * Where is the window really?  A program that does not listen while a film runs (Oblivion) still believes the place that it wished for,
 * but the desktop has put the window somewhere else.  Then a strip of the certain colour stays free.  So the place is looked up in the
 * picture of the desktop: a row and a column of the colour that are exactly as long as the window is wide and high.  This runs four times
 * for each picture (once for each corner).  If other windows are in front, so that nothing fits, the program is believed.
 */
static const char vs_text[] =
    "#version 300 es\n"
    "precision highp float; precision highp int; precision highp sampler2D;\n"
    "uniform sampler2D desk; uniform vec4 part; uniform vec2 size; uniform vec3 key; uniform int flip, full; out vec2 at; flat out vec2 off;\n"
    "bool seen(ivec2 p) {\n"
    "    if (p.x < 0 || p.y < 0 || p.x >= int(size.x) || p.y >= int(size.y)) return false;\n"
    "    if (flip != 0) p.y = int(size.y) - 1 - p.y;\n"
    "    vec3 c = texelFetch(desk, p, 0).rgb; float s = min(c.r / key.r, 1.0); vec3 d = abs(c - key * s);\n"
    "    return s > 0.2 && max(d.x, max(d.y, d.z)) < (s > 0.995 ? 0.003 : 0.011);\n"
    "}\n"
    "vec2 look() {\n"
    "    ivec4 r = ivec4(part); ivec2 n = r.zw - r.xy, c = r.xy + n / 2;\n"
    "    if (full != 0 || n.x < 16 || n.y < 16) return vec2(0.0);\n"
    "    if (seen(ivec2(r.x, c.y)) && !seen(ivec2(r.x - 1, c.y)) && seen(ivec2(r.z - 1, c.y)) && seen(ivec2(c.x, r.y)) && !seen(ivec2(c.x, r.y - 1)) && seen(ivec2(c.x, r.w - 1))) return vec2(0.0);\n"
    "    for (int i = 0; i <= 48; i++) {\n"
    "        if (i > 0) c = ivec2((vec2((i - 1) % 8, (i - 1) / 8) + 0.5) * size / vec2(8.0, 6.0));\n"
    "        if (!seen(c)) continue;\n"
    "        ivec2 a = c;\n"
    "        while (c.x - a.x < n.x && seen(ivec2(a.x - 1, c.y))) a.x--;\n"
    "        while (c.y - a.y < n.y && seen(ivec2(c.x, a.y - 1))) a.y--;\n"
    "        if (seen(ivec2(a.x + n.x - 1, c.y)) && !seen(ivec2(a.x + n.x, c.y)) && seen(ivec2(c.x, a.y + n.y - 1)) && !seen(ivec2(c.x, a.y + n.y))) return vec2(a - r.xy);\n"
    "    }\n"
    "    return vec2(0.0);\n"
    "}\n"
    "void main() {\n"
    "    off = look(); vec2 c = vec2(gl_VertexID & 1, gl_VertexID >> 1); at = mix(part.xy, part.zw, c) + off;\n"
    "    gl_Position = vec4(at / size * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";
static const char fs_text[] =
    "#version 300 es\n"
    "precision highp float; precision highp int; precision highp sampler2D;\n"
    "uniform sampler2D desk, pic; uniform vec2 size; uniform vec4 area, from; uniform vec3 key; uniform int flip, full;\n"
    "in vec2 at; flat in vec2 off; out vec4 o;\n"
    /* How much of the picture is to be seen here: 0 nothing, less than 1 in the shadow of another window (the colour is only darker then) */
    "float seen(ivec2 p) {\n"
    "    if (flip != 0) p.y = int(size.y) - 1 - p.y;\n"
    "    vec3 c = texelFetch(desk, clamp(p, ivec2(0), ivec2(size) - 1), 0).rgb; float s = min(c.r / key.r, 1.0); vec3 d = abs(c - key * s);\n"
    "    return s > 0.2 && max(d.x, max(d.y, d.z)) < (s > 0.995 ? 0.003 : 0.011) ? s : 0.0;\n"
    "}\n"
    "void main() {\n"
    "    ivec2 p = ivec2(floor(at)); float s = seen(p);\n"
    /* A window that Proton shows larger has a last line and a last column with a mixture of colours */
    "    if (s == 0.0) {\n"
    "        if (full == 0 || max(seen(p - ivec2(1, 0)), max(seen(p - ivec2(0, 1)), seen(p - ivec2(1, 1)))) == 0.0) discard;\n"
    "        s = 1.0;\n"
    "    }\n"
    "    vec2 k = (at - off - area.xy) / (area.zw - area.xy);\n"
    "    o = vec4(k == clamp(k, 0.0, 1.0) ? texture(pic, mix(from.xy, from.zw, k)).rgb * s : vec3(0.0), 1.0);\n"
    "}\n";

void uwp_x3d_say(const char *text)
{
    info_report("straight drawing: %s", text);
}

void uwp_x3d_kick(void)
{
    gpu_thread_x3d(0);
}

void uwp_d3d_trim(void);                    /* native/uwp_d3d.c */
int uwp_heaps_text(char *s, int cap);

/*
 * A program wants a texture or a buffer of this size.  In the thread of the graphics card, without the lock of all devices.
 * A game that comes into another area loads some hundred MB within a second.  When the memory of the app was full, the device
 * of Direct3D was lost and the app ended.  So Linux is asked for memory in time, and the game waits until it is there.
 */
int uwp_x3d_room(uint32_t mb)
{
    static int64_t trimmed, tired;
    static unsigned waited;
    int need = MIN(mb, 1024), left = uwp_memory_left();
    int64_t start, now;
    char text[80];

    if (left == INT_MAX || left > 280 + need) {
        return 1;
    }
    uwp_memory_want(380 + need);
    start = now = get_clock();
    if (!trimmed || now - trimmed > 5 * NANOSECONDS_PER_SECOND) {
        uwp_d3d_trim();
        trimmed = get_clock();
    }
    if (now > tired) {
        while (uwp_memory_left() < 200 + need && now - start < 2 * NANOSECONDS_PER_SECOND) {
            g_usleep(4000);
            now = get_clock();
        }
        if (now - start > 50 * SCALE_MS && (++waited <= 20 || !(waited & (waited - 1)))) {
            info_report("straight drawing: waited %d ms for memory, number %u, %s", (int)((now - start) / SCALE_MS), waited,
                        uwp_memory_text(text, sizeof(text)));
        }
    }
    left = uwp_memory_left();
    if (left < 200 + need) {
        /* Linux has nothing more to give for now. */
        tired = get_clock() + 3 * NANOSECONDS_PER_SECOND;
    }
    return left > 70 + need;
}

void *uwp_x3d_possible(void)
{
    return gpu_thread_on() ? uwp_present_device() : NULL;
}

static GLuint shader(GLenum type, const char *text)
{
    GLuint s = glCreateShader(type);
    GLint ok = 0;
    char say[300] = "";

    glShaderSource(s, 1, &text, NULL);
    glCompileShader(s);
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        glGetShaderInfoLog(s, sizeof(say), NULL, say);
        error_report("x3d: shader: %s", say);
    }
    return s;
}

static bool use_own(EGLContext share)
{
    static const EGLint att[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
    GLint ok = 0;

    if (own != EGL_NO_CONTEXT) {
        return eglMakeCurrent(qemu_egl_display, qemu_uwp_surface(own), qemu_uwp_surface(own), own);
    }
    image_new = (ImageNew)eglGetProcAddress("eglCreateImageKHR");
    image_free = (ImageFree)eglGetProcAddress("eglDestroyImageKHR");
    image_use = (ImageUse)eglGetProcAddress("glEGLImageTargetTexture2DOES");
    own = eglCreateContext(qemu_egl_display, qemu_egl_config, share, att);
    if (own == EGL_NO_CONTEXT || !image_new || !image_free || !image_use) {
        error_report("x3d: no context for pictures over the desktop: %s", qemu_egl_get_error_string());
        return false;
    }
    if (!eglMakeCurrent(qemu_egl_display, qemu_uwp_surface(own), qemu_uwp_surface(own), own)) {
        error_report("x3d: the context cannot be used: %s", qemu_egl_get_error_string());
        return false;
    }
    prog = glCreateProgram();
    glAttachShader(prog, shader(GL_VERTEX_SHADER, vs_text));
    glAttachShader(prog, shader(GL_FRAGMENT_SHADER, fs_text));
    glLinkProgram(prog);
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        error_report("x3d: the program for the desktop cannot be used");
        return false;
    }
    glUseProgram(prog);
    glUniform1i(glGetUniformLocation(prog, "desk"), 0);
    glUniform1i(glGetUniformLocation(prog, "pic"), 1);
    u_size = glGetUniformLocation(prog, "size");
    u_part = glGetUniformLocation(prog, "part");
    u_area = glGetUniformLocation(prog, "area");
    u_from = glGetUniformLocation(prog, "from");
    u_key = glGetUniformLocation(prog, "key");
    u_flip = glGetUniformLocation(prog, "flip");
    u_full = glGetUniformLocation(prog, "full");
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    return true;
}

static void forget(struct Known *k)
{
    if (k->tex) {
        glDeleteTextures(1, &k->tex);
    }
    if (k->image) {
        image_free(qemu_egl_display, k->image);
    }
    memset(k, 0, sizeof(*k));
}

static GLuint texture_of(const X3DPicture *p)
{
    static const EGLint none[] = { EGL_NONE };
    static int said;
    struct Known *k = NULL;

    for (int i = 0; i < ARRAY_SIZE(known); i++) {
        if (known[i].serial == p->serial) {
            known[i].used = turn;
            return known[i].tex;
        }
        if (!k || turn - known[i].used > turn - k->used) {
            k = &known[i];
        }
    }
    forget(k);
    k->serial = p->serial;
    k->used = turn;
    k->image = image_new(qemu_egl_display, EGL_NO_CONTEXT, EGL_D3D11_TEXTURE_ANGLE, p->texture, none);
    if (!k->image) {
        if (said++ < 5) {
            error_report("x3d: a picture cannot be used (%s)", qemu_egl_get_error_string());
        }
        return 0;
    }
    glGenTextures(1, &k->tex);
    glBindTexture(GL_TEXTURE_2D, k->tex);
    image_use(GL_TEXTURE_2D, k->image);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return k->tex;
}

int uwp_x3d_count(void)
{
    const struct X3DHost *h = uwp_x3d_loaded();

    return h && !failed ? h->devices() : 0;
}

/* The pictures of all programs into the picture of the desktop: out has a copy of desk already, the first line first; flip: desk has the last line first */
void uwp_x3d_over(egl_fb *out, egl_fb *desk, bool flip)
{
    const struct X3DHost *h = uwp_x3d_loaded();
    EGLContext ctx = eglGetCurrentContext();
    X3DPicture p[4];
    int n = h && !failed ? h->pictures(p, ARRAY_SIZE(p), qemu_clock_get_ms(QEMU_CLOCK_VIRTUAL)) : 0;

    if (!n || !desk->texture || !out->texture || ctx == EGL_NO_CONTEXT) {
        return;
    }
    if (!use_own(ctx)) {
        failed = true;
        eglMakeCurrent(qemu_egl_display, qemu_uwp_surface(ctx), qemu_uwp_surface(ctx), ctx);
        return;
    }
    turn++;
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, out->texture, 0);
    glViewport(0, 0, out->width, out->height);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, desk->texture);
    glActiveTexture(GL_TEXTURE1);
    glUniform2f(u_size, desk->width, desk->height);
    glUniform1i(u_flip, flip);
    for (int i = 0; i < n; i++) {
        GLuint t = p[i].x1 > p[i].x0 && p[i].y1 > p[i].y0 ? texture_of(&p[i]) : 0;
        float x0 = p[i].x0, y0 = p[i].y0, x1 = p[i].x1, y1 = p[i].y1;

        if (!t) {
            continue;
        }
        glUniform4f(u_part, p[i].full ? 0 : x0, p[i].full ? 0 : y0, p[i].full ? desk->width : x1, p[i].full ? desk->height : y1);
        if (p[i].full) {
            /* The screen can have another size than the program believes (Proton), or than it wanted: as large as possible, and black around it */
            float w = (p[i].u1 - p[i].u0) * p[i].w, d = (p[i].v1 - p[i].v0) * p[i].h, k = MIN(desk->width / w, desk->height / d);

            x0 = floorf((desk->width - w * k) / 2);
            y0 = floorf((desk->height - d * k) / 2);
            x1 = x0 + w * k;
            y1 = y0 + d * k;
        }
        glUniform4f(u_area, x0, y0, x1, y1);
        glUniform1i(u_full, p[i].full);
        glBindTexture(GL_TEXTURE_2D, t);
        glUniform3f(u_key, (p[i].key >> 16 & 255) / 255.0f, (p[i].key >> 8 & 255) / 255.0f, (p[i].key & 255) / 255.0f);
        glUniform4f(u_from, p[i].u0, p[i].v0, p[i].u1, p[i].v1);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        uwp_x3d_shown++;
    }
    for (int i = 0; i < ARRAY_SIZE(known); i++) {
        if (known[i].serial && turn - known[i].used > 600) {
            forget(&known[i]);
        }
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
    eglMakeCurrent(qemu_egl_display, qemu_uwp_surface(ctx), qemu_uwp_surface(ctx), ctx);
}

/*
 * After the last program has ended.  Direct3D and its driver keep the memory of textures and buffers for the next ones, on
 * the Xbox about 1 GB after half an hour of a big game, and Linux and its browser had too little then.  They really delete
 * them some pictures later, so this is done three times.  Returns when to come again, -1: nothing to do.
 */
static int tidy(const struct X3DHost *h)
{
    static bool had;
    static int64_t next;
    static int left;
    char before[80], after[80], heaps[120];
    int64_t now;

    if (h->devices()) {
        had = true;
        next = 0;
        return -1;
    }
    if (had) {
        had = false;
        left = 3;
        next = get_clock() + NANOSECONDS_PER_SECOND;
    }
    if (!next) {
        return -1;
    }
    now = get_clock();
    if (now >= next) {
        uwp_memory_text(before, sizeof(before));
        if (left == 3 && uwp_heaps_text(heaps, sizeof(heaps))) {
            info_report("straight drawing: the last program has ended, %s", heaps);
        }
        h->tidy();
        uwp_d3d_trim();
        info_report("straight drawing: tidied up after the last program, %s, before: %s", uwp_memory_text(after, sizeof(after)), before);
        if (left == 1 && uwp_heaps_text(heaps, sizeof(heaps))) {
            info_report("straight drawing: now %s", heaps);
        }
        next = --left ? now + 3 * NANOSECONDS_PER_SECOND : 0;
    }
    return next ? MAX((next - now) / SCALE_MS, 1) : -1;
}

/* Draws what the programs have handed over.  Returns when to come again (ms, -1: when there is something), *news: a new picture is there. */
int uwp_x3d_work(bool *news)
{
    const struct X3DHost *h = uwp_x3d_loaded();
    int n = 0, ms = h ? h->run(6, &n) : -1, t = h && !failed ? tidy(h) : -1;

    *news = n;
    return ms < 0 ? t : t < 0 ? ms : MIN(ms, t);
}

/* For the log, once a minute: what the programs that draw straight have done meanwhile */
void uwp_x3d_line(void)
{
    static X3DCounts last;
    static unsigned shown;
    static int64_t then;
    const struct X3DHost *h = uwp_x3d_loaded();
    int64_t now = get_clock();
    X3DCounts c;

    if (!h) {
        return;
    }
    h->counts(&c);
    if (c.pictures != last.pictures && then) {
        double n = c.pictures - last.pictures, s = (now - then) / 1e9;
        char parts[160] = "";

        if (c.longest >= 40) {
            snprintf(parts, sizeof(parts), " (draws %.0f, new programs %.0f, new textures and buffers %.0f, their data %.0f, copies and pictures %.0f)",
                     c.parts[0], c.parts[1], c.parts[2], c.parts[3], c.parts[4]);
        }
        fprintf(stderr, "straight drawing: %.1f pictures/s, %.1f on the screen; for each one %.0f draws in %.1f pieces with %.3f MB, %.1f ms of work, "
                "%.2f read back; %u new programs in %.0f ms; the longest piece %.0f ms%s; there are %u textures with %d MB, %u buffers with %d MB in "
                "%u pieces of memory, %u programs; waited %u times until the graphics card had its data, %u ms\n", n / s, (uwp_x3d_shown - shown) / s, (c.draws - last.draws) / n,
                (c.pieces - last.pieces) / n, (c.bytes - last.bytes) / n / 1048576, (c.ms - last.ms) / n, (c.reads - last.reads) / n,
                c.programs - last.programs, c.programs_ms - last.programs_ms, c.longest, parts, c.textures, (int)(c.texture_bytes >> 20),
                c.buffers, (int)(c.buffer_bytes >> 20), c.buffers_real, c.kept, c.way - last.way, c.way_ms - last.way_ms);
        fflush(stderr);
    }
    last = c;
    shown = uwp_x3d_shown;
    then = now;
}
