# Fills the graphics memory with big pictures, looks at them again, and gives them back: what Steam and big web pages can do.
# usage: fill.py <MB> <rounds> [seconds to keep them]
import ctypes as C, sys, time, random
egl = C.CDLL("libEGL.so.1"); gl = C.CDLL("libGL.so.1")
P, I, U = C.c_void_p, C.c_int, C.c_uint
for n, r, a in (("eglGetPlatformDisplay", P, [U, P, P]), ("eglInitialize", U, [P, P, P]), ("eglBindAPI", U, [U]), ("eglChooseConfig", U, [P, P, P, I, P]),
                ("eglCreateContext", P, [P, P, P, P]), ("eglMakeCurrent", U, [P, P, P, P]), ("eglGetError", I, [])):
    f = getattr(egl, n); f.restype = r; f.argtypes = a
gl.glGetString.restype = C.c_char_p
gl.glTexImage2D.argtypes = [U, I, I, I, I, I, U, U, P]; gl.glTexSubImage2D.argtypes = [U, I, I, I, I, I, U, U, P]
gl.glReadPixels.argtypes = [I, I, I, I, U, U, P]; gl.glClearColor.argtypes = [C.c_float] * 4
d = egl.eglGetPlatformDisplay(0x31DD, None, None); egl.eglInitialize(d, None, None); egl.eglBindAPI(0x30A2)
cfg, num = P(), I(); egl.eglChooseConfig(d, (I * 5)(0x3033, 1, 0x3040, 8, 0x3038), C.byref(cfg), 1, C.byref(num))
ctx = egl.eglCreateContext(d, cfg, None, None)
if not egl.eglMakeCurrent(d, None, None, ctx): print("no context, error 0x%x" % egl.eglGetError()); sys.exit(1)
print("drawn by", gl.glGetString(0x1F01).decode(), "| OpenGL", gl.glGetString(0x1F02).decode(), flush=True)
S = 2048; want = int(sys.argv[1]) // 16; row = (C.c_ubyte * (S * 64 * 4))(*([85] * (S * 64 * 4)))
def errors():
    e = []
    while True:
        x = gl.glGetError()
        if not x or len(e) > 5: return e
        e.append(hex(x))
for rnd in range(int(sys.argv[2])):
    t0 = time.time(); tex = (U * want)(); fb = (U * want)(); gl.glGenTextures(want, tex); gl.glGenFramebuffers(want, fb); slow = 0; bad = 0; err = []
    for i in range(want):
        t = time.time(); gl.glBindTexture(0xDE1, tex[i]); gl.glTexParameteri(0xDE1, 0x2801, 0x2601)
        gl.glTexImage2D(0xDE1, 0, 0x8058, S, S, 0, 0x1908, 0x1401, None)
        gl.glTexSubImage2D(0xDE1, 0, 0, 0, S, 64, 0x1908, 0x1401, row)
        gl.glBindFramebuffer(0x8D40, fb[i]); gl.glFramebufferTexture2D(0x8D40, 0x8CE0, 0xDE1, tex[i], 0)
        gl.glEnable(0xC11); gl.glScissor(0, 64, S, S - 64); gl.glClearColor(i % 200 / 255, rnd / 255, 0.5, 1); gl.glClear(0x4000); gl.glDisable(0xC11)
        gl.glFinish(); err += errors(); slow = max(slow, time.time() - t)
        if i % 16 == 15: print("  round %d: %d MB after %.1f s, the slowest %.2f s, errors %s" % (rnd + 1, (i + 1) * 16, time.time() - t0, slow, err or "none"), flush=True); err = []
    time.sleep(float(sys.argv[3]) if len(sys.argv) > 3 else 1)
    px = (C.c_ubyte * 4)()
    for i in range(want):
        gl.glBindFramebuffer(0x8D40, fb[i]); gl.glReadPixels(100, 1000, 1, 1, 0x1908, 0x1401, px)
        if abs(px[0] - i % 200) > 1 or abs(px[1] - rnd) > 1: bad += 1
    gl.glDeleteTextures(want, tex); gl.glDeleteFramebuffers(want, fb); gl.glFinish()
    print("round %d: %d pictures, %d wrong, errors %s, %.1f s" % (rnd + 1, want, bad, errors() or "none", time.time() - t0), flush=True)
