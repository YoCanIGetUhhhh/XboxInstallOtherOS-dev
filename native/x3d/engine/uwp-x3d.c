/*
 * Direct3D 9 programs in Linux that draw straight with the graphics card of the console: their pictures over the desktop.
 *
 * The desktop comes from virglrenderer as a texture, as always.  A program that draws straight fills its window with one certain
 * colour (X3D_KEY), and wherever the desktop has this colour, its picture is put.  So menus and other windows in front of it, and
 * the mouse pointer, are right without any further knowledge.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "qemu/osdep.h"
#include "qemu/timer.h"
#include "qemu/error-report.h"
#include "ui/egl-helpers.h"
#include "x3d-proto.h"
#include "x3d-host.h"

#ifndef EGL_D3D11_TEXTURE_ANGLE
#define EGL_D3D11_TEXTURE_ANGLE 0x3484
#endif

/* In native/uwp_x3d.c */
const struct X3DHost *uwp_x3d_loaded(void);
void *uwp_x3d_texture(void *shared);
void uwp_x3d_texture_free(void *texture);

typedef void *(EGLAPIENTRY *ImageNew)(EGLDisplay, EGLContext, EGLenum, void *, const EGLint *);
typedef EGLBoolean (EGLAPIENTRY *ImageFree)(EGLDisplay, void *);
typedef void (EGLAPIENTRY *ImageUse)(GLenum, void *);
static ImageNew image_new;
static ImageFree image_free;
static ImageUse image_use;

static EGLContext own = EGL_NO_CONTEXT;     /* a context of its own: nobody has to put anything back */
static bool failed;
static GLuint prog, vao;
static GLint u_size, u_part, u_from, u_key, u_what;

/* The textures of x3d.dll, as the graphics library knows them */
static struct Known {
    uint32_t serial;
    unsigned used;
    GLuint tex;
    void *image, *d3d;
} known[16];
static unsigned turn;

static const char vs_text[] =
    "#version 300 es\n"
    "precision highp float;\n"
    "uniform vec4 part; uniform vec2 size; out vec2 at;\n"
    "void main() {\n"
    "    vec2 c = vec2(gl_VertexID & 1, gl_VertexID >> 1); at = mix(part.xy, part.zw, c);\n"
    "    gl_Position = vec4(at / size * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";
static const char fs_text[] =
    "#version 300 es\n"
    "precision highp float; precision highp int; precision highp sampler2D;\n"
    "uniform sampler2D desk, pic; uniform vec2 size; uniform vec4 part, from; uniform vec3 key; uniform int what;\n"
    "in vec2 at; out vec4 o;\n"
    "vec3 dot_at(ivec2 p) { return texelFetch(desk, clamp(p, ivec2(0), ivec2(size) - 1), 0).rgb; }\n"
    "bool is_key(vec3 c) { vec3 d = abs(c - key); return max(d.x, max(d.y, d.z)) < 0.003; }\n"
    "void main() {\n"
    "    bool here = is_key(dot_at(ivec2(floor(at))));\n"
    "    if (what == 1) {\n"
    "        if (!here) discard;\n"
    "        o = vec4(texture(pic, mix(from.xy, from.zw, (at - part.xy) / (part.zw - part.xy))).rgb, 1.0);\n"
    "    } else if (here) {\n"
    "        o = vec4(0.0, 0.0, 0.0, 1.0);\n"
    "    } else {\n"                /* the desktop, smooth if it is shown larger, but without the colour of the window next door */
    "        vec2 b = at - 0.5, f = fract(b); ivec2 i = ivec2(floor(b)); vec3 sum = vec3(0.0); float all = 0.0;\n"
    "        for (int k = 0; k < 4; k++) {\n"
    "            ivec2 n = ivec2(k & 1, k >> 1); vec3 c = dot_at(i + n);\n"
    "            float w = (n.x == 1 ? f.x : 1.0 - f.x) * (n.y == 1 ? f.y : 1.0 - f.y);\n"
    "            if (!is_key(c)) { sum += c * w; all += w; }\n"
    "        }\n"
    "        o = vec4(sum / max(all, 0.0001), 1.0);\n"
    "    }\n"
    "}\n";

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

static bool begin(EGLSurface win, EGLContext share)
{
    static const EGLint att[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
    GLint ok = 0;

    image_new = (ImageNew)eglGetProcAddress("eglCreateImageKHR");
    image_free = (ImageFree)eglGetProcAddress("eglDestroyImageKHR");
    image_use = (ImageUse)eglGetProcAddress("glEGLImageTargetTexture2DOES");
    own = eglCreateContext(qemu_egl_display, qemu_egl_config, share, att);
    if (own == EGL_NO_CONTEXT || !image_new || !image_free || !image_use) {
        error_report("x3d: no context for pictures over the desktop: %s", qemu_egl_get_error_string());
        return false;
    }
    if (!eglMakeCurrent(qemu_egl_display, win, win, own)) {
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
    u_from = glGetUniformLocation(prog, "from");
    u_key = glGetUniformLocation(prog, "key");
    u_what = glGetUniformLocation(prog, "what");
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0, 0, 0, 1);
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
    if (k->d3d) {
        uwp_x3d_texture_free(k->d3d);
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
    k->d3d = uwp_x3d_texture(p->shared);
    k->image = k->d3d ? image_new(qemu_egl_display, EGL_NO_CONTEXT, EGL_D3D11_TEXTURE_ANGLE, k->d3d, none) : NULL;
    if (!k->image) {
        if (said++ < 5) {
            error_report("x3d: a picture cannot be used (%s)", k->d3d ? qemu_egl_get_error_string() : "no texture");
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

    return h ? h->devices() : 0;
}

/* The desktop with the pictures of all programs into the buffer of the screen, a context of our own stays current.
   Returns false if there is nothing special to do: then the desktop alone is shown as always. */
bool uwp_x3d_compose(EGLSurface win, EGLContext share, egl_fb *desk, int ww, int wh)
{
    const struct X3DHost *h = uwp_x3d_loaded();
    X3DPicture p[4];
    int n = h ? h->pictures(p, ARRAY_SIZE(p), qemu_clock_get_ms(QEMU_CLOCK_VIRTUAL)) : 0;
    double s;
    int dw, dh;

    if (!n || failed || !desk->texture) {
        return false;
    }
    if (own == EGL_NO_CONTEXT && !begin(win, share)) {
        failed = true;
        return false;
    }
    if (!eglMakeCurrent(qemu_egl_display, win, win, own)) {
        failed = true;
        error_report("x3d: the buffer of the screen cannot be used: %s", qemu_egl_get_error_string());
        return false;
    }
    turn++;
    s = MIN((double)ww / desk->width, (double)wh / desk->height);
    dw = desk->width * s;
    dh = desk->height * s;
    glClear(GL_COLOR_BUFFER_BIT);
    glViewport((ww - dw) / 2, (wh - dh) / 2, dw, dh);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, desk->texture);
    glUniform2f(u_size, desk->width, desk->height);
    glUniform3f(u_key, (p[0].key >> 16 & 255) / 255.0f, (p[0].key >> 8 & 255) / 255.0f, (p[0].key & 255) / 255.0f);
    glUniform4f(u_part, 0, 0, desk->width, desk->height);
    glUniform1i(u_what, 0);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glActiveTexture(GL_TEXTURE1);
    glUniform1i(u_what, 1);
    for (int i = 0; i < n; i++) {
        GLuint t = p[i].x1 > p[i].x0 && p[i].y1 > p[i].y0 ? texture_of(&p[i]) : 0;

        if (t) {
            glBindTexture(GL_TEXTURE_2D, t);
            glUniform4f(u_part, p[i].x0, p[i].y0, p[i].x1, p[i].y1);
            glUniform4f(u_from, p[i].u0, p[i].v0, p[i].u1, p[i].v1);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        }
    }
    for (int i = 0; i < ARRAY_SIZE(known); i++) {
        if (known[i].serial && turn - known[i].used > 600) {
            forget(&known[i]);
        }
    }
    glFlush();
    return true;
}
