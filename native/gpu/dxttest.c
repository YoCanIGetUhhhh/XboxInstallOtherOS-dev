/* dxttest: do compressed textures (DXT/S3TC, which most games since about 2000 use) arrive as they should?
   gcc -O2 -o dxttest dxttest.c -lEGL -lGLESv2.  Each block of 4 x 4 pixels has a colour of its own; every block of every size
   of the picture is drawn and compared. */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef GL_COMPRESSED_RGB_S3TC_DXT1_EXT
#define GL_COMPRESSED_RGB_S3TC_DXT1_EXT 0x83F0
#define GL_COMPRESSED_RGBA_S3TC_DXT1_EXT 0x83F1
#define GL_COMPRESSED_RGBA_S3TC_DXT3_EXT 0x83F2
#define GL_COMPRESSED_RGBA_S3TC_DXT5_EXT 0x83F3
#endif
static GLint u_size, u_lod;
static int bad, tests, errors;
static unsigned col(int x, int y, int l, int salt) { unsigned h = (x * 7 + y * 13 + l * 5 + salt * 3 + (x ^ y)) & 7; return h ? h : 5; }   /* bit 0 red, 1 green, 2 blue */
static void block(unsigned char *p, GLenum f, unsigned c)
{
    unsigned short v = (c & 1 ? 31 << 11 : 0) | (c & 2 ? 63 << 5 : 0) | (c & 4 ? 31 : 0);
    if (f == GL_COMPRESSED_RGBA_S3TC_DXT3_EXT) { memset(p, 0xaa, 8); p += 8; }
    else if (f == GL_COMPRESSED_RGBA_S3TC_DXT5_EXT) { p[0] = 0xaa; p[1] = 0; memset(p + 2, 0, 6); p += 8; }
    p[0] = v; p[1] = v >> 8; p[2] = v; p[3] = v >> 8; memset(p + 4, 0, 4);
}
static int gl(const char *what) { GLenum e = glGetError(); if (e) { errors++; if (errors < 20) printf("  %s: OpenGL error 0x%x\n", what, e); return 1; } return 0; }
static void check(GLenum f, int w, int h, int lod, int salt, int sx, int sy)
{
    int bw = (w + 3) / 4, bh = (h + 3) / 4, alpha = f == GL_COMPRESSED_RGBA_S3TC_DXT3_EXT || f == GL_COMPRESSED_RGBA_S3TC_DXT5_EXT ? 0xaa : 255, wrong = 0;
    static unsigned char px[128 * 128 * 4];
    glViewport(0, 0, bw, bh); glUniform2f(u_size, w, h); glUniform1f(u_lod, lod); glDrawArrays(GL_TRIANGLES, 0, 3); memset(px, 7, sizeof px); glReadPixels(0, 0, bw, bh, GL_RGBA, GL_UNSIGNED_BYTE, px); gl("draw");
    for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) {
        unsigned c = x == sx && y == sy && lod == 0 ? 7 : col(x, y, lod, salt); unsigned char *p = px + (y * bw + x) * 4;
        if (abs(p[0] - (c & 1 ? 255 : 0)) > 2 || abs(p[1] - (c & 2 ? 255 : 0)) > 2 || abs(p[2] - (c & 4 ? 255 : 0)) > 2 || abs(p[3] - alpha) > 2) {
            if (!wrong++ && bad < 12) printf("  format %x, %d x %d, size %d, block %d,%d: %d %d %d %d, should be colour %u alpha %d\n", f, w, h, lod, x, y, p[0], p[1], p[2], p[3], c, alpha); }
    }
    tests++; bad += wrong != 0;
}
static void one(GLenum f, int w, int h, int mips, int storage, int salt)
{
    static unsigned char d[128 * 128 * 16]; int bs = f == GL_COMPRESSED_RGBA_S3TC_DXT3_EXT || f == GL_COMPRESSED_RGBA_S3TC_DXT5_EXT ? 16 : 8, n = 1; GLuint t;
    if (mips) for (int m = w > h ? w : h; m > 1; m >>= 1) n++;
    glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    if (storage) glTexStorage2D(GL_TEXTURE_2D, n, f, w, h);
    int e = gl("storage");
    for (int l = 0; l < n && !e; l++) {
        int lw = w >> l ? w >> l : 1, lh = h >> l ? h >> l : 1, bw = (lw + 3) / 4, bh = (lh + 3) / 4;
        for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) block(d + (y * bw + x) * bs, f, col(x, y, l, salt));
        if (storage) glCompressedTexSubImage2D(GL_TEXTURE_2D, l, 0, 0, lw, lh, f, bw * bh * bs, d); else glCompressedTexImage2D(GL_TEXTURE_2D, l, f, lw, lh, 0, bw * bh * bs, d);
        e = gl("upload");
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, n - 1); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    if (e) { bad++; tests++; printf("  format %x, %d x %d: not possible\n", f, w, h); } else {
        for (int l = 0; l < n; l++) check(f, w >> l ? w >> l : 1, h >> l ? h >> l : 1, l, salt, -1, -1);
        if (w >= 16 && h >= 16) { block(d, f, 7); glCompressedTexSubImage2D(GL_TEXTURE_2D, 0, 8, 8, 4, 4, f, bs, d); gl("change of a block"); check(f, w, h, 0, salt, 2, 2); }
    }
    glDeleteTextures(1, &t);
}
int main(void)
{
    PFNEGLGETPLATFORMDISPLAYEXTPROC gp = (void *)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay d = gp ? gp(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, 0) : EGL_NO_DISPLAY; EGLint a, b, n; EGLConfig c; static const EGLint ca[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_NONE }, cx[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
    if (!d || !eglInitialize(d, &a, &b)) { printf("no EGL\n"); return 1; }
    eglBindAPI(EGL_OPENGL_ES_API); if (!eglChooseConfig(d, ca, &c, 1, &n) || n < 1) { printf("no EGL config\n"); return 1; }
    EGLContext x = eglCreateContext(d, c, EGL_NO_CONTEXT, cx); if (!x || !eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, x)) { printf("no OpenGL ES 3\n"); return 1; }
    const char *ext = (const char *)glGetString(GL_EXTENSIONS); int s3 = strstr(ext, "GL_EXT_texture_compression_s3tc ") != 0, d1 = strstr(ext, "GL_EXT_texture_compression_dxt1") != 0, d5 = strstr(ext, "GL_ANGLE_texture_compression_dxt5") != 0;
    printf("renderer %s; s3tc %d, dxt1 %d, dxt5 %d\n", glGetString(GL_RENDERER), s3, d1, d5);
    if (!s3 && !d1) { printf("DXT TEST: not offered\n"); return 2; }
    GLuint fb, ft, p = glCreateProgram(), va; const char *vs = "#version 300 es\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0); }",
        *fs = "#version 300 es\nprecision highp float; uniform sampler2D t; uniform vec2 size; uniform float lod; out vec4 c;\nvoid main() { vec2 q = min(floor(gl_FragCoord.xy) * 4.0 + 2.0, size - 0.5); c = textureLod(t, q / size, lod); }";
    GLuint v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER); glShaderSource(v, 1, &vs, 0); glShaderSource(f, 1, &fs, 0); glCompileShader(v); glCompileShader(f); glAttachShader(p, v); glAttachShader(p, f); glLinkProgram(p); glUseProgram(p);
    u_size = glGetUniformLocation(p, "size"); u_lod = glGetUniformLocation(p, "lod"); glGenVertexArrays(1, &va); glBindVertexArray(va);
    glGenTextures(1, &ft); glBindTexture(GL_TEXTURE_2D, ft); glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 128, 128); glGenFramebuffers(1, &fb); glBindFramebuffer(GL_FRAMEBUFFER, fb); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ft, 0); gl("start");
    static const GLenum fm[] = { GL_COMPRESSED_RGB_S3TC_DXT1_EXT, GL_COMPRESSED_RGBA_S3TC_DXT1_EXT, GL_COMPRESSED_RGBA_S3TC_DXT3_EXT, GL_COMPRESSED_RGBA_S3TC_DXT5_EXT };
    static const short good[][3] = { { 64, 64, 1 }, { 256, 64, 1 }, { 32, 32, 0 }, { 4, 4, 0 }, { 4, 4, 1 }, { 100, 20, 0 }, { 256, 256, 1 } }, odd[][3] = { { 1, 1, 0 }, { 2, 2, 0 }, { 6, 6, 0 }, { 13, 7, 0 }, { 30, 100, 0 }, { 66, 34, 1 } };
    for (int k = 0; k < 4; k++) for (int s = 0; s < 2; s++) for (unsigned i = 0; i < sizeof good / sizeof *good; i++) one(fm[k], good[i][0], good[i][1], good[i][2], s, i + k);
    printf("DXT TEST %s: %d tests, %d wrong, %d errors\n", bad || errors ? "FAIL" : "PASS", tests, bad, errors); fflush(stdout); bad = tests = errors = 0;
    for (int k = 0; k < 4; k++) for (int s = 0; s < 2; s++) for (unsigned i = 0; i < sizeof odd / sizeof *odd; i++) one(fm[k], odd[i][0], odd[i][1], odd[i][2], s, i + k);
    printf("DXT ODD SIZES %s: %d tests, %d wrong, %d errors\n", bad || errors ? "FAIL" : "PASS", tests, bad, errors);
    return 0;
}
