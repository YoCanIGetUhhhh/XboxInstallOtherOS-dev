/* texup.exe [seconds for each]: what does it cost to give the graphics card new pixels or new corners with Direct3D 9?  Small window, so
   that only the work of the processor counts.  "own" is the thread of the program, "rest" the other threads of it (WineD3D's). */
#define COBJMACROS
#include <windows.h>
#include <d3d9.h>
#include <stdio.h>
static IDirect3D9 *d; static IDirect3DDevice9 *dev; static double secs = 2; static HWND w;
static double now(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart / f.QuadPart; }
static double sum(FILETIME *k, FILETIME *u) { return (((ULONGLONG)k->dwHighDateTime << 32 | k->dwLowDateTime) + ((ULONGLONG)u->dwHighDateTime << 32 | u->dwLowDateTime)) / 1e7; }
static double own(void) { FILETIME a, b, k, u; GetThreadTimes(GetCurrentThread(), &a, &b, &k, &u); return sum(&k, &u); }
static double all(void) { FILETIME a, b, k, u; GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u); return sum(&k, &u); }
typedef struct { float x, y, z, w; DWORD c; float u, v; } V;
#define FVF_V (D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1)
static double t0, o0, a0; static int pics;
static void begin(void) { t0 = now(); o0 = own(); a0 = all(); pics = 0; }
static int go(void) { MSG m; while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m); IDirect3DDevice9_Present(dev, 0, 0, 0, 0); pics++; return now() - t0 < secs; }
static void end(const char *what, const char *how, double mb, int bad)
{
    double t = now() - t0, o = own() - o0, a = all() - a0; int k = pics ? pics : 1;
    printf("%-12s %-26s %6.1f pictures/s, %5.2f MB each; ms for a picture: %6.2f, own %6.2f, rest %6.2f; rest for a MB %6.2f%s\n", what, how, k / t, mb, 1000 * t / k, 1000 * o / k, 1000 * (a - o) / k, mb > 0 ? 1000 * (a - o) / k / mb : 0, bad ? "  ERRORS" : ""); fflush(stdout);
}
static void small(int i, IDirect3DTexture9 *t)
{
    float x = (i % 40) * 8.f, y = (i / 40) * 8.f; V v[4] = { { x, y, .5f, 1, 0xffffffff, 0, 0 }, { x + 4, y, .5f, 1, 0xffffffff, 1, 0 }, { x, y + 4, .5f, 1, 0xffffffff, 0, 1 }, { x + 4, y + 4, .5f, 1, 0xffffffff, 1, 1 } };
    IDirect3DDevice9_SetTexture(dev, 0, (IDirect3DBaseTexture9 *)t); IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, v, sizeof *v);
}
static const struct { const char *n; D3DFORMAT f; int bits, block; } F[] = {
    { "A8R8G8B8", D3DFMT_A8R8G8B8, 32, 0 }, { "X8R8G8B8", D3DFMT_X8R8G8B8, 32, 0 }, { "R5G6B5", D3DFMT_R5G6B5, 16, 0 }, { "X1R5G5B5", D3DFMT_X1R5G5B5, 16, 0 }, { "A1R5G5B5", D3DFMT_A1R5G5B5, 16, 0 }, { "A4R4G4B4", D3DFMT_A4R4G4B4, 16, 0 },
    { "DXT1", D3DFMT_DXT1, 4, 1 }, { "DXT5", D3DFMT_DXT5, 8, 1 }, { "L8", D3DFMT_L8, 8, 0 }, { "A8L8", D3DFMT_A8L8, 16, 0 }, { "P8", D3DFMT_P8, 8, 0 } };
#define N 16
static void textures(int side)
{
    static const char *ways[] = { "managed", "dynamic", "memory and UpdateTexture", "memory and UpdateSurface" }; char how[60];
    for (unsigned i = 0; i < sizeof F / sizeof *F; i++) {
        if (FAILED(IDirect3D9_CheckDeviceFormat(d, 0, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, 0, D3DRTYPE_TEXTURE, F[i].f))) { printf("%-12s not there\n", F[i].n); continue; }
        for (int m = 0; m < 4; m++) {
            IDirect3DTexture9 *t[N] = { 0 }, *s[N] = { 0 }; int bad = 0; HRESULT hr;
            for (int k = 0; k < N; k++) { hr = IDirect3DDevice9_CreateTexture(dev, side, side, 1, m == 1 ? D3DUSAGE_DYNAMIC : 0, F[i].f, m == 0 ? D3DPOOL_MANAGED : D3DPOOL_DEFAULT, &t[k], 0); bad += FAILED(hr); if (m > 1) { hr = IDirect3DDevice9_CreateTexture(dev, side, side, 1, 0, F[i].f, D3DPOOL_SYSTEMMEM, &s[k], 0); bad += FAILED(hr); } }
            int rows = F[i].block ? side / 4 : side, row = F[i].block ? side * F[i].bits / 2 : side * F[i].bits / 8;
            if (!bad) { begin(); do { IDirect3DDevice9_BeginScene(dev); IDirect3DDevice9_SetFVF(dev, FVF_V);
                for (int k = 0; k < N; k++) { D3DLOCKED_RECT r; IDirect3DTexture9 *to = m > 1 ? s[k] : t[k]; if (FAILED(IDirect3DTexture9_LockRect(to, 0, &r, 0, m == 1 ? D3DLOCK_DISCARD : 0))) { bad++; continue; } for (int y = 0; y < rows; y++) memset((char *)r.pBits + y * r.Pitch, pics + y + k, row); IDirect3DTexture9_UnlockRect(to, 0);
                    if (m == 2) bad += FAILED(IDirect3DDevice9_UpdateTexture(dev, (IDirect3DBaseTexture9 *)s[k], (IDirect3DBaseTexture9 *)t[k])); if (m == 3) { IDirect3DSurface9 *a, *b; IDirect3DTexture9_GetSurfaceLevel(s[k], 0, &a); IDirect3DTexture9_GetSurfaceLevel(t[k], 0, &b); bad += FAILED(IDirect3DDevice9_UpdateSurface(dev, a, 0, b, 0)); IDirect3DSurface9_Release(a); IDirect3DSurface9_Release(b); }
                    small(k, t[k]); }
                IDirect3DDevice9_EndScene(dev); } while (go()); }
            sprintf(how, "%s, %d", ways[m], side); end(F[i].n, how, (double)row * rows * N / 1048576, bad); IDirect3DDevice9_SetTexture(dev, 0, 0); for (int k = 0; k < N; k++) { if (t[k]) IDirect3DTexture9_Release(t[k]); if (s[k]) IDirect3DTexture9_Release(s[k]); }
            if (side < 256 && m == 0) break;
        }
    }
}
static void corners(void)
{
    IDirect3DTexture9 *t; IDirect3DDevice9_CreateTexture(dev, 64, 64, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &t, 0); static V v[3000]; for (int i = 0; i < 3000; i++) v[i] = (V){ i % 300, i / 300 * 8 + (i & 1) * 4, .5f, 1, 0xffffffff, i & 1, 0 };
    static const int many[] = { 4, 60, 600 }; IDirect3DVertexBuffer9 *vb; IDirect3DDevice9_CreateVertexBuffer(dev, 1 << 20, D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, FVF_V, D3DPOOL_DEFAULT, &vb, 0); char how[60]; IDirect3DDevice9_SetTexture(dev, 0, (IDirect3DBaseTexture9 *)t);
    for (int c = 0; c < 3; c++) for (int m = 0; m < 4; m++) { int k = many[c], at = 0; begin(); do { IDirect3DDevice9_BeginScene(dev); IDirect3DDevice9_SetFVF(dev, FVF_V); for (int i = 0; i < 150; i++) {
            if (m == 0) IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, k - 2, v, sizeof *v);
            else if (m == 1) IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLEFAN, k - 2, v, sizeof *v);
            else { void *p; if ((at + k) * sizeof(V) > 1 << 20 || (m == 3)) at = 0; IDirect3DVertexBuffer9_Lock(vb, at * sizeof(V), k * sizeof(V), &p, at ? D3DLOCK_NOOVERWRITE : D3DLOCK_DISCARD); memcpy(p, v, k * sizeof(V)); IDirect3DVertexBuffer9_Unlock(vb); IDirect3DDevice9_SetStreamSource(dev, 0, vb, 0, sizeof(V)); IDirect3DDevice9_DrawPrimitive(dev, D3DPT_TRIANGLESTRIP, at, k - 2); at += k; } }
        IDirect3DDevice9_EndScene(dev); } while (go()); sprintf(how, "%s, %d", m == 0 ? "UP" : m == 1 ? "UP, fans" : m == 2 ? "buffer, one after another" : "buffer, new each time", k); end("150 draws", how, 150. * k * sizeof(V) / 1048576, 0); }
    IDirect3DDevice9_SetStreamSource(dev, 0, 0, 0, 0); IDirect3DVertexBuffer9_Release(vb);
    /* the same with states that change between the draws */
    begin(); do { IDirect3DDevice9_BeginScene(dev); IDirect3DDevice9_SetFVF(dev, FVF_V); for (int i = 0; i < 150; i++) { IDirect3DDevice9_SetTexture(dev, 0, i & 1 ? 0 : (IDirect3DBaseTexture9 *)t); IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHABLENDENABLE, i & 1); IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHATESTENABLE, i >> 1 & 1); IDirect3DDevice9_SetRenderState(dev, D3DRS_SHADEMODE, i & 2 ? D3DSHADE_FLAT : D3DSHADE_GOURAUD); IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLEFAN, 4, v, sizeof *v); }
        IDirect3DDevice9_EndScene(dev); } while (go()); end("150 draws", "UP, states change", 0, 0); IDirect3DDevice9_SetRenderState(dev, D3DRS_SHADEMODE, D3DSHADE_GOURAUD); IDirect3DDevice9_SetTexture(dev, 0, 0); IDirect3DTexture9_Release(t);
}
static void whole(int x, int y)
{
    /* a whole picture: read back, changed, given again */
    IDirect3DSurface9 *rt, *m, *old; IDirect3DDevice9_GetRenderTarget(dev, 0, &old); IDirect3DDevice9_CreateRenderTarget(dev, x, y, D3DFMT_X8R8G8B8, 0, 0, 0, &rt, 0); IDirect3DDevice9_CreateOffscreenPlainSurface(dev, x, y, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &m, 0); char how[60];
    for (int k = 0; k < 3; k++) { int bad = 0; begin(); do { D3DLOCKED_RECT r; IDirect3DDevice9_SetRenderTarget(dev, 0, rt); IDirect3DDevice9_BeginScene(dev); IDirect3DDevice9_SetFVF(dev, FVF_V); for (int i = 0; i < 20; i++) small(i, 0); IDirect3DDevice9_EndScene(dev);
        if (k != 1) bad += FAILED(IDirect3DDevice9_GetRenderTargetData(dev, rt, m)); bad += FAILED(IDirect3DSurface9_LockRect(m, &r, 0, 0)); if (r.pBits) memset(r.pBits, pics, 64); IDirect3DSurface9_UnlockRect(m); if (k) bad += FAILED(IDirect3DDevice9_UpdateSurface(dev, m, 0, rt, 0)); IDirect3DDevice9_SetRenderTarget(dev, 0, old); } while (go());
        sprintf(how, "%s, %d x %d", k == 0 ? "read" : k == 1 ? "given" : "read and given", x, y); end("picture", how, x * y * 4. / 1048576, bad); }
    IDirect3DSurface9_Release(rt); IDirect3DSurface9_Release(m); IDirect3DSurface9_Release(old);
}
/* One way of drawing for a long time: which one looks like a certain game in the log of the engine?  About 110 draws in each picture */
static void draws(int n, IDirect3DTexture9 *t, int kind, IDirect3DVertexBuffer9 *vb, int size)
{
    static V v[64]; if (!v[0].c) for (int i = 0; i < 64; i++) v[i] = (V){ i * 3, i / 8 * 4 + (i & 1) * 4, .5f, 1, 0xffffffff, i & 1, 0 };
    for (int i = 0; i < n; i++) {
        if (kind & 1) { IDirect3DDevice9_SetTexture(dev, 0, i & 1 ? 0 : (IDirect3DBaseTexture9 *)t); IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHABLENDENABLE, i & 1); IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHATESTENABLE, i >> 1 & 1); }
        if (vb) { void *p; if (SUCCEEDED(IDirect3DVertexBuffer9_Lock(vb, 0, size, &p, D3DLOCK_DISCARD))) { memcpy(p, v, 8 * sizeof *v); IDirect3DVertexBuffer9_Unlock(vb); } IDirect3DDevice9_SetStreamSource(dev, 0, vb, 0, sizeof(V)); IDirect3DDevice9_DrawPrimitive(dev, D3DPT_TRIANGLEFAN, 0, 6); }
        else IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLEFAN, 6, v, sizeof *v); }
}
static void one(char k)
{
    int x = k == 'B' || k == 'E' ? 1280 : 960, y = 720, bad = 0, vs = k == 'C' ? 65536 : 1 << 20; IDirect3DSurface9 *rt = 0, *m = 0, *old; IDirect3DTexture9 *t, *s[16], *q[16]; IDirect3DVertexBuffer9 *vb = 0; D3DLOCKED_RECT r;
    IDirect3DDevice9_GetRenderTarget(dev, 0, &old); IDirect3DDevice9_CreateTexture(dev, 64, 64, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &t, 0); if (k == 'C' || k == 'H') IDirect3DDevice9_CreateVertexBuffer(dev, vs, D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, FVF_V, D3DPOOL_DEFAULT, &vb, 0);
    IDirect3DDevice9_CreateRenderTarget(dev, x, y, D3DFMT_X8R8G8B8, 0, 0, k == 'G', &rt, 0); IDirect3DDevice9_CreateOffscreenPlainSurface(dev, x, y, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &m, 0);
    for (int i = 0; i < 16; i++) { IDirect3DDevice9_CreateTexture(dev, 256, 256, 1, 0, D3DFMT_A1R5G5B5, D3DPOOL_SYSTEMMEM, &s[i], 0); IDirect3DDevice9_CreateTexture(dev, 256, 256, 1, 0, D3DFMT_A1R5G5B5, D3DPOOL_DEFAULT, &q[i], 0); }
    static const char *const name[] = { "A read and given 960 x 720", "B read and given 1280 x 720", "C 64 KB buffer, new each time", "D 16 textures A1R5G5B5", "E given 1280 x 720", "F only the draws", "G lockable picture 960 x 720", "H 1 MB buffer, new each time" };
    begin(); do {
        IDirect3DDevice9_SetRenderTarget(dev, 0, rt); IDirect3DDevice9_BeginScene(dev); IDirect3DDevice9_SetFVF(dev, FVF_V); IDirect3DDevice9_Clear(dev, 0, 0, D3DCLEAR_TARGET, pics & 255, 1, 0);
        if (k == 'D') for (int i = 0; i < 16; i++) { bad += FAILED(IDirect3DTexture9_LockRect(s[i], 0, &r, 0, 0)); memset(r.pBits, pics, 131072); IDirect3DTexture9_UnlockRect(s[i], 0); bad += FAILED(IDirect3DDevice9_UpdateTexture(dev, (IDirect3DBaseTexture9 *)s[i], (IDirect3DBaseTexture9 *)q[i])); small(i, q[i]); }
        draws(110, t, 1, vb, k == 'C' || k == 'H' ? 0 : 0); IDirect3DDevice9_EndScene(dev);
        if (k == 'A' || k == 'B') { bad += FAILED(IDirect3DDevice9_GetRenderTargetData(dev, rt, m)); bad += FAILED(IDirect3DSurface9_LockRect(m, &r, 0, 0)); memset(r.pBits, pics, 4000); IDirect3DSurface9_UnlockRect(m); bad += FAILED(IDirect3DDevice9_UpdateSurface(dev, m, 0, rt, 0)); }
        if (k == 'E') { bad += FAILED(IDirect3DSurface9_LockRect(m, &r, 0, 0)); memset(r.pBits, pics, 4000); IDirect3DSurface9_UnlockRect(m); bad += FAILED(IDirect3DDevice9_UpdateSurface(dev, m, 0, rt, 0)); }
        if (k == 'G') { bad += FAILED(IDirect3DSurface9_LockRect(rt, &r, 0, 0)); memset(r.pBits, pics, 4000); IDirect3DSurface9_UnlockRect(rt); }
        IDirect3DDevice9_StretchRect(dev, rt, 0, old, 0, D3DTEXF_NONE); IDirect3DDevice9_SetRenderTarget(dev, 0, old); } while (go());
    end("one way", name[k - 'A'], 0, bad); IDirect3DDevice9_SetTexture(dev, 0, 0); IDirect3DDevice9_SetStreamSource(dev, 0, 0, 0, 0);
    IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHABLENDENABLE, 0); IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHATESTENABLE, 0);
    if (vb) IDirect3DVertexBuffer9_Release(vb); IDirect3DTexture9_Release(t); IDirect3DSurface9_Release(rt); IDirect3DSurface9_Release(m); IDirect3DSurface9_Release(old); for (int i = 0; i < 16; i++) { IDirect3DTexture9_Release(s[i]); IDirect3DTexture9_Release(q[i]); }
}
int main(int n, char **a)
{
    if (n > 1) secs = atof(a[1]);
    w = CreateWindowA("static", "texup", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 340, 280, 0, 0, 0, 0); d = Direct3DCreate9(D3D_SDK_VERSION); if (!d) { printf("no Direct3D 9\n"); return 1; }
    D3DPRESENT_PARAMETERS p = { .BackBufferWidth = 320, .BackBufferHeight = 240, .BackBufferFormat = D3DFMT_X8R8G8B8, .BackBufferCount = 1, .SwapEffect = D3DSWAPEFFECT_DISCARD, .hDeviceWindow = w, .Windowed = 1, .PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE };
    HRESULT hr = IDirect3D9_CreateDevice(d, 0, D3DDEVTYPE_HAL, w, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &p, &dev); if (FAILED(hr)) { printf("no device 0x%lx\n", hr); return 1; }
    IDirect3DDevice9_SetRenderState(dev, D3DRS_LIGHTING, 0); IDirect3DDevice9_SetRenderState(dev, D3DRS_ZENABLE, 0); IDirect3DDevice9_SetRenderState(dev, D3DRS_CULLMODE, D3DCULL_NONE);
    begin(); while (go()) ; end("nothing", "only the picture", 0, 0);
    const char *what = n > 2 ? a[2] : "tcw"; if (strchr(what, 't')) { textures(256); textures(64); } if (strchr(what, 'c')) corners(); if (strchr(what, 'w')) { whole(640, 480); whole(1280, 720); } for (const char *c = what; *c; c++) if (*c >= 'A' && *c <= 'H') one(*c);
    printf("TEXUP END\n"); fflush(stdout); return 0;
}
