/* draws.exe <folder with libEGL_new.dll and libGLESv2_new.dll> : what a draw costs in ANGLE, with the calls that virglrenderer makes.
   Each line changes one more thing between two draws. */
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
typedef void *P; typedef unsigned U; typedef int I; typedef intptr_t N;
#define E(r, n, a) typedef r (WINAPI *n##_t) a; static n##_t n;
E(P, eglGetPlatformDisplayEXT, (U, P, const I *)) E(U, eglInitialize, (P, I *, I *)) E(U, eglChooseConfig, (P, const I *, P *, I, I *)) E(P, eglCreateContext, (P, P, P, const I *)) E(U, eglMakeCurrent, (P, P, P, P)) E(P, eglGetProcAddress, (const char *)) E(I, eglGetError, (void)) E(U, eglBindAPI, (U))
#define G(r, n, a) E(r, n, a)
#define GLS G(const char *, glGetString, (U)) G(U, glCreateShader, (U)) G(void, glShaderSource, (U, I, const char **, const I *)) G(void, glCompileShader, (U)) G(void, glGetShaderInfoLog, (U, I, I *, char *)) G(U, glCreateProgram, (void)) G(void, glAttachShader, (U, U)) G(void, glBindAttribLocation, (U, U, const char *)) G(void, glLinkProgram, (U)) G(void, glGetProgramiv, (U, U, I *)) G(void, glGetProgramInfoLog, (U, I, I *, char *)) G(void, glUseProgram, (U)) \
 G(I, glGetUniformLocation, (U, const char *)) G(void, glUniform4uiv, (I, I, const U *)) G(void, glUniform1i, (I, I)) G(void, glGenBuffers, (I, U *)) G(void, glBindBuffer, (U, U)) G(void, glBufferData, (U, N, const void *, U)) G(void, glBufferSubData, (U, N, N, const void *)) G(void, glVertexAttribPointer, (U, I, U, U, I, const void *)) G(void, glEnableVertexAttribArray, (U)) G(void, glVertexAttribDivisor, (U, U)) \
 G(void, glDrawElementsInstanced, (U, I, U, const void *, I)) G(void, glDrawElements, (U, I, U, const void *)) G(void, glDrawRangeElements, (U, U, U, I, U, const void *)) G(void, glFinish, (void)) G(void, glFlush, (void)) G(void, glGenTextures, (I, U *)) G(void, glBindTexture, (U, U)) G(void, glActiveTexture, (U)) G(void, glTexImage2D, (U, I, I, I, I, I, U, U, const void *)) G(void, glTexParameteri, (U, U, I)) G(void, glGenFramebuffers, (I, U *)) G(void, glBindFramebuffer, (U, U)) \
 G(void, glFramebufferTexture2D, (U, U, U, U, I)) G(void, glViewport, (I, I, I, I)) G(U, glGetError, (void)) G(void, glGenVertexArrays, (I, U *)) G(void, glBindVertexArray, (U)) G(void, glBindBufferBase, (U, U, U)) G(U, glGetUniformBlockIndex, (U, const char *)) G(void, glUniformBlockBinding, (U, U, U)) G(void, glBindBufferRange, (U, U, U, N, N)) G(void, glEnable, (U)) G(void, glDisable, (U)) G(void, glDepthFunc, (U)) G(void, glBlendFunc, (U, U)) G(U, glCheckFramebufferStatus, (U)) G(P, glMapBufferRange, (U, N, N, U)) G(U, glUnmapBuffer, (U))
GLS
#undef G
static double now(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart / f.QuadPart; }
#define NB 100
static U vbo[NB], ibo[NB], vao[NB], tex[40], ubo[2]; static U data[4096];
static U program(int i, int consts, int block)
{
    char vs[2000], fs[2000]; const char *v = vs, *f = fs; I ok; char log[600] = ""; U p = glCreateProgram(), a = glCreateShader(0x8B31), b = glCreateShader(0x8B30);
    snprintf(vs, sizeof vs, "#version 300 es\nprecision highp float; precision highp int;\nin vec4 a0; in vec4 a1; in vec4 a2; in vec4 a3;\n%s\nout vec4 v0; out vec4 v1; out vec4 v2;\nvoid main() { vec4 r; r.x = dot(a0, uintBitsToFloat(c[0])); r.y = dot(a0, uintBitsToFloat(c[1])); r.z = dot(a0, uintBitsToFloat(c[2])); r.w = 1.0; gl_Position = r + vec4(4.0, 0.0, 0.0, 0.0); v0 = a2 * uintBitsToFloat(c[%d]); v1 = a3 + a1 * %d.0; v2 = a3 * uintBitsToFloat(c[9]); }\n",
             block ? "layout(std140) uniform B { uvec4 c[16]; };" : consts > 16 ? "uniform uvec4 c[256];" : "uniform uvec4 c[16];", consts - 1, i + 1);
    snprintf(fs, sizeof fs, "#version 300 es\nprecision highp float; precision highp int;\nin vec4 v0; in vec4 v1; in vec4 v2; uniform sampler2D s0; uniform sampler2D s1;\n%s\nout vec4 o;\nvoid main() { vec4 r = texture(s0, v1.xy) * v0; r = r * uintBitsToFloat(k[0]) + uintBitsToFloat(k[1]); r += texture(s1, v2.xy) * uintBitsToFloat(k[2]); o = r + vec4(%d.0 / 255.0); }\n",
             block ? "layout(std140) uniform K { uvec4 k[4]; };" : "uniform uvec4 k[4];", i);
    glShaderSource(a, 1, &v, 0); glCompileShader(a); glShaderSource(b, 1, &f, 0); glCompileShader(b); glAttachShader(p, a); glAttachShader(p, b);
    for (int k = 0; k < 4; k++) { char n[4] = { 'a', '0' + k, 0 }; glBindAttribLocation(p, k, n); }
    glLinkProgram(p); glGetProgramiv(p, 0x8B82, &ok); if (!ok) { glGetShaderInfoLog(a, 600, 0, log); printf("vs %s\n", log); glGetShaderInfoLog(b, 600, 0, log); printf("fs %s\n", log); glGetProgramInfoLog(p, 600, 0, log); printf("link %s\n", log); exit(1); }
    glUseProgram(p); glUniform1i(glGetUniformLocation(p, "s0"), 0); glUniform1i(glGetUniformLocation(p, "s1"), 1);
    if (block) { glUniformBlockBinding(p, glGetUniformBlockIndex(p, "B"), 0); glUniformBlockBinding(p, glGetUniformBlockIndex(p, "K"), 1); }
    return p;
}
static void attribs(int divisor)
{
    glVertexAttribPointer(0, 3, 0x1406, 0, 36, (void *)0); glVertexAttribPointer(1, 3, 0x1406, 0, 36, (void *)12); glVertexAttribPointer(2, 4, 0x1401, 1, 36, (void *)24); glVertexAttribPointer(3, 2, 0x1406, 0, 36, (void *)28);
    if (divisor) for (int k = 0; k < 4; k++) glVertexAttribDivisor(k, 0);
}
enum { UNI = 1, VB = 2, IB = 4, TEX = 8, PROG = 16, STATE = 32, VAO = 64, BIG = 128, BLOCK = 256, PART = 512, DIVI = 1024, ERR = 2048, REST = 4096, BSUB = 8192, FUNI = 16384 };
static void run(const char *name, int what, int draws)
{
    static U pr[4][12]; int kind = what & BLOCK ? 2 : what & BIG ? 1 : 0; if (!pr[kind][0]) for (int i = 0; i < 12; i++) pr[kind][i] = program(i, kind == 1 ? 256 : 16, kind == 2);
    glUseProgram(pr[kind][0]); I vl = glGetUniformLocation(pr[kind][0], "c"), fl = glGetUniformLocation(pr[kind][0], "k"); glBindVertexArray(0); glBindBuffer(0x8892, vbo[0]); attribs(1); for (int k = 0; k < 4; k++) glEnableVertexAttribArray(k); glBindBuffer(0x8893, ibo[0]);
    if (kind == 2) { glBindBufferBase(0x8A11, 0, ubo[0]); glBindBufferBase(0x8A11, 1, ubo[1]); }
    double best = 1e9, bestall = 0;
    for (int round = 0; round < 3; round++) {
        glFinish(); double a = now();
        for (int i = 0; i < draws; i++) {
            int m = i * 7 % NB; data[0] = i; data[60] = i;
            if (what & PROG && i % 16 == 0) { U p = pr[kind][i / 16 % 12]; glUseProgram(p); vl = glGetUniformLocation(p, "c"); fl = glGetUniformLocation(p, "k"); }
            if (what & UNI) { if (kind == 2) { glBindBuffer(0x8A11, ubo[0]); glBufferSubData(0x8A11, 0, 256, data); glBindBuffer(0x8A11, ubo[1]); glBufferSubData(0x8A11, 0, 64, data); } else { glUniform4uiv(vl, what & PART ? 12 : kind == 1 ? 256 : 16, data); if (!(what & FUNI)) glUniform4uiv(fl, 4, data); } }
            if (what & TEX && i % 4 == 0) { glActiveTexture(0x84C0); glBindTexture(0x0DE1, tex[i / 4 % 40]); glActiveTexture(0x84C1); glBindTexture(0x0DE1, tex[(i / 4 + 9) % 40]); }
            if (what & STATE && i % 16 == 0) { if (i / 16 % 3 == 2) glEnable(0x0BE2); else glDisable(0x0BE2); glBlendFunc(0x0302, 0x0303); }
            if (what & VAO) glBindVertexArray(vao[m]); else { if (what & VB) { glBindBuffer(0x8892, vbo[m]); attribs(what & DIVI); } if (what & IB) glBindBuffer(0x8893, ibo[m]); }
            if (what & BSUB) { glBindBuffer(0x8892, vbo[m]); glBufferSubData(0x8892, 0, 1344, data); }
            if (what & ERR) for (int k = 0; k < 6; k++) glGetError();
            if (what & REST) glDrawElementsInstanced(4, 96, 0x1403, 0, 1); else glDrawElements(4, 96, 0x1403, 0);
        }
        double b = now(); glFinish(); double c = now(); if (b - a < best) { best = b - a; bestall = c - a; }
    }
    printf("%-64s %7.2f us a draw, %7.2f with the graphics card, error %x\n", name, best * 1e6 / draws, bestall * 1e6 / draws, glGetError()); fflush(stdout);
}
/* this ANGLE is made for apps: it asks for its other half with LoadPackagedLibrary, which only works in a package */
static wchar_t folder[MAX_PATH];
static HMODULE WINAPI load_from(LPCWSTR name, DWORD r) { wchar_t p[MAX_PATH * 2]; (void)r; swprintf(p, sizeof p / sizeof *p, L"%ls\\%ls", folder, name); HMODULE h = LoadLibraryExW(p, NULL, LOAD_WITH_ALTERED_SEARCH_PATH); return h ? h : LoadLibraryW(name); }
static int replace_import(HMODULE m, const char *fn, void *to)
{
    BYTE *b = (BYTE *)m; IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew); IMAGE_DATA_DIRECTORY d = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT]; int n = 0;
    for (IMAGE_IMPORT_DESCRIPTOR *i = (IMAGE_IMPORT_DESCRIPTOR *)(b + d.VirtualAddress); i->Name; i++) {
        IMAGE_THUNK_DATA *o = (IMAGE_THUNK_DATA *)(b + (i->OriginalFirstThunk ? i->OriginalFirstThunk : i->FirstThunk)), *t = (IMAGE_THUNK_DATA *)(b + i->FirstThunk);
        for (; o->u1.AddressOfData; o++, t++) if (!(o->u1.Ordinal & IMAGE_ORDINAL_FLAG) && !strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(b + o->u1.AddressOfData))->Name, fn)) { DWORD old; VirtualProtect(&t->u1.Function, 8, PAGE_READWRITE, &old); t->u1.Function = (ULONGLONG)to; VirtualProtect(&t->u1.Function, 8, old, &old); n++; }
    }
    return n;
}
int main(int n, char **a)
{
    char path[MAX_PATH]; SetDllDirectoryA(a[1]); snprintf(path, sizeof path, "%s\\libGLESv2_new.dll", a[1]); MultiByteToWideChar(CP_ACP, 0, a[1], -1, folder, MAX_PATH); HMODULE g = LoadLibraryA(path); if (g) replace_import(g, "LoadPackagedLibrary", (void *)load_from); snprintf(path, sizeof path, "%s\\libEGL_new.dll", a[1]); HMODULE e = LoadLibraryA(path); if (e) printf("lookups replaced: %d\n", replace_import(e, "LoadPackagedLibrary", (void *)load_from)); if (!e || !g) { printf("no ANGLE: %lu\n", GetLastError()); return 1; }
    eglGetProcAddress = (eglGetProcAddress_t)(void *)GetProcAddress(e, "eglGetProcAddress");
#define L(f) f = (f##_t)(void *)GetProcAddress(e, #f); if (!f) f = (f##_t)eglGetProcAddress(#f); if (!f) printf("no %s\n", #f);
    L(eglGetPlatformDisplayEXT) L(eglInitialize) L(eglChooseConfig) L(eglCreateContext) L(eglMakeCurrent) L(eglGetError) L(eglBindAPI)
#define G(r, f, x) f = (f##_t)(void *)GetProcAddress(g, #f); if (!f) f = (f##_t)eglGetProcAddress(#f); if (!f) printf("no %s\n", #f);
    GLS
    I da[] = { 0x3203, 0x3208, 0x3038 }; P dpy = eglGetPlatformDisplayEXT(0x3202, 0, da); I ma, mi; if (!eglInitialize(dpy, &ma, &mi)) { printf("eglInitialize %x\n", eglGetError()); return 1; }
    eglBindAPI(0x30A0); I ca[] = { 0x3033, 1, 0x3040, 0x40, 0x3038 }; P cfg; I nc = 0; eglChooseConfig(dpy, ca, &cfg, 1, &nc); I xa[] = { 0x3098, 3, n > 2 ? 0x31B3 : 0x3038, 1, 0x3038 }; P ctx = eglCreateContext(dpy, nc ? cfg : 0, 0, xa); if (!ctx || !eglMakeCurrent(dpy, 0, 0, ctx)) { printf("context %x\n", eglGetError()); return 1; }
    printf("%s | %s%s\n", glGetString(0x1F01), glGetString(0x1F02), n > 2 ? " | without checks (EGL_CONTEXT_OPENGL_NO_ERROR)" : "");
    static float v[64 * 9]; static uint16_t q[96]; for (int i = 0; i < 64; i++) { v[i * 9] = i * .001f; v[i * 9 + 1] = (i & 7) * .001f; v[i * 9 + 5] = 1; v[i * 9 + 7] = (i & 7) / 8.f; } for (int i = 0; i < 96; i++) q[i] = i % 3 + i / 3;
    glGenBuffers(NB, vbo); glGenBuffers(NB, ibo); glGenVertexArrays(NB, vao); glGenBuffers(2, ubo); for (int i = 0; i < 2; i++) { glBindBuffer(0x8A11, ubo[i]); glBufferData(0x8A11, 256, data, 0x88E8); }
    for (int m = 0; m < NB; m++) { glBindVertexArray(0); glBindBuffer(0x8892, vbo[m]); glBufferData(0x8892, sizeof v, v, 0x88E4); glBindBuffer(0x8893, ibo[m]); glBufferData(0x8893, sizeof q, q, 0x88E4); glBindVertexArray(vao[m]); glBindBuffer(0x8892, vbo[m]); attribs(1); for (int k = 0; k < 4; k++) glEnableVertexAttribArray(k); glBindBuffer(0x8893, ibo[m]); }
    glGenTextures(40, tex); for (int t = 0; t < 40; t++) { glBindTexture(0x0DE1, tex[t]); glTexImage2D(0x0DE1, 0, 0x8058, 16, 16, 0, 0x1908, 0x1401, data); glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2800, 0x2601); } glActiveTexture(0x84C1); glBindTexture(0x0DE1, tex[1]); glActiveTexture(0x84C0); glBindTexture(0x0DE1, tex[0]);
    U ft, fb, dt; glGenTextures(1, &ft); glBindTexture(0x0DE1, ft); glTexImage2D(0x0DE1, 0, 0x8058, 320, 240, 0, 0x1908, 0x1401, 0); glGenTextures(1, &dt); glBindTexture(0x0DE1, dt); glTexImage2D(0x0DE1, 0, 0x88F0, 320, 240, 0, 0x84F9, 0x84FA, 0); glGenFramebuffers(1, &fb); glBindFramebuffer(0x8D40, fb); glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, ft, 0); glFramebufferTexture2D(0x8D40, 0x821A, 0x0DE1, dt, 0); glViewport(0, 0, 320, 240); glBindTexture(0x0DE1, tex[0]); glEnable(0x0B71); printf("frame %x, error %x\n", glCheckFramebufferStatus(0x8D40), glGetError());
    int D = 20000; run("warm up", UNI | VB | IB | TEX | PROG | STATE, D);
    run("nothing changes", 0, D); run("constants of the vertex shader (16)", UNI | FUNI, D); run("constants of both shaders (16 + 4)", UNI, D); run("constants of both shaders (256 + 4)", UNI | BIG, D); run("12 of 256 constants + 4", UNI | BIG | PART, D); run("constants of both shaders in buffers", UNI | BLOCK, D);
    run("vertex buffer", VB, D); run("vertex buffer, and divisors", VB | DIVI, D); run("index buffer", IB, D); run("vertex and index buffer", VB | IB, D); run("vertex and index buffer by a vertex array", VAO, D); run("textures, every 4th", TEX, D); run("program, every 16th", PROG, D); run("blending, every 16th", STATE, D);
    run("all, like virglrenderer", UNI | VB | IB | TEX | PROG | STATE | DIVI | ERR | REST, D); run("all, 256 constants", UNI | VB | IB | TEX | PROG | STATE | DIVI | ERR | REST | BIG, D); run("all, without glGetError and divisors", UNI | VB | IB | TEX | PROG | STATE, D); run("all, with vertex arrays", UNI | VAO | TEX | PROG | STATE, D); run("all, with vertex arrays and constants in buffers", UNI | VAO | TEX | PROG | STATE | BLOCK, D); run("vertex buffer is filled before each draw", VB | BSUB, D);
    return 0;
}
