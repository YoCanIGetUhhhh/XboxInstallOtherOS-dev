/* ddtest.exe: DirectDraw as the games of 1995 to 2002 used it: full screen, 8, 16 and 32 bits, a palette, blits with a colour that is left out, flips; and 3D of DirectX 7. */
#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <d3d.h>
#include <stdio.h>
static IDirectDraw7 *dd; static HWND w; static int ok, bad;
static double now(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart / f.QuadPart; }
static LRESULT CALLBACK wp(HWND h, UINT m, WPARAM a, LPARAM l) { return DefWindowProcA(h, m, a, l); }
static void pump(void) { MSG m; while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m); }
static void say(int good, const char *f, ...) { va_list a; va_start(a, f); printf(good ? "OK    " : "WRONG "); vprintf(f, a); printf("\n"); va_end(a); fflush(stdout); if (good) ok++; else bad++; }
/* what is on the screen at a place, as Windows shows it */
static DWORD screen(int x, int y) { HDC d = GetDC(0); COLORREF c = GetPixel(d, x, y); ReleaseDC(0, d); return GetRValue(c) << 16 | GetGValue(c) << 8 | GetBValue(c); }
static int near_(DWORD a, DWORD b, int t) { for (int i = 0; i < 24; i += 8) if (abs((int)(a >> i & 255) - (int)(b >> i & 255)) > t) return 0; return 1; }
static DWORD value(int bpp, int r, int g, int b) { return bpp == 8 ? (r ? 1 : g ? 2 : b ? 3 : 0) : bpp == 16 ? (r >> 3 << 11 | g >> 2 << 5 | b >> 3) : (r << 16 | g << 8 | b); }
static void fill(IDirectDrawSurface7 *s, int bpp, int x0, int y0, int wd, int h, DWORD v)
{
    DDSURFACEDESC2 d = { .dwSize = sizeof d }; HRESULT hr = IDirectDrawSurface7_Lock(s, 0, &d, DDLOCK_WAIT, 0); if (FAILED(hr)) { say(0, "Lock 0x%lx", hr); return; }
    for (int y = y0; y < y0 + h; y++) for (int x = x0; x < x0 + wd; x++) { char *p = (char *)d.lpSurface + y * d.lPitch; if (bpp == 8) p[x] = v; else if (bpp == 16) ((WORD *)p)[x] = v; else ((DWORD *)p)[x] = v; }
    IDirectDrawSurface7_Unlock(s, 0);
}
static DWORD get(IDirectDrawSurface7 *s, int bpp, int x, int y)
{
    DDSURFACEDESC2 d = { .dwSize = sizeof d }; DWORD v = 0xdeadbeef; if (FAILED(IDirectDrawSurface7_Lock(s, 0, &d, DDLOCK_WAIT | DDLOCK_READONLY, 0))) return v;
    char *p = (char *)d.lpSurface + y * d.lPitch; v = bpp == 8 ? (BYTE)p[x] : bpp == 16 ? ((WORD *)p)[x] : ((DWORD *)p)[x] & 0xffffff; IDirectDrawSurface7_Unlock(s, 0); return v;
}
static void mode(int W, int H, int bpp)
{
    IDirectDrawSurface7 *front, *back, *spr; DDSURFACEDESC2 d = { .dwSize = sizeof d }; HRESULT hr; IDirectDrawPalette *pal = 0; double t0 = now();
    hr = IDirectDraw7_SetDisplayMode(dd, W, H, bpp, 0, 0); if (FAILED(hr)) { say(0, "mode %d x %d, %d bits: 0x%lx", W, H, bpp, hr); return; }
    double t1 = now(); d.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT; d.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX; d.dwBackBufferCount = 1; hr = IDirectDraw7_CreateSurface(dd, &d, &front, 0);
    if (FAILED(hr)) { say(0, "screen %d x %d, %d bits: 0x%lx", W, H, bpp, hr); return; }
    DDSCAPS2 cap = { .dwCaps = DDSCAPS_BACKBUFFER }; IDirectDrawSurface7_GetAttachedSurface(front, &cap, &back);
    if (bpp == 8) { PALETTEENTRY e[256] = { { 0 } }; e[1].peRed = 255; e[2].peGreen = 255; e[3].peBlue = 255; IDirectDraw7_CreatePalette(dd, DDPCAPS_8BIT | DDPCAPS_ALLOW256, e, &pal, 0); IDirectDrawSurface7_SetPalette(front, pal); }
    DDSURFACEDESC2 o = { .dwSize = sizeof o, .dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT, .dwWidth = 64, .dwHeight = 64 }; o.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN; IDirectDraw7_CreateSurface(dd, &o, &spr, 0);
    fill(spr, bpp, 0, 0, 64, 64, value(bpp, 0, 0, 0)); fill(spr, bpp, 16, 16, 32, 32, value(bpp, 0, 255, 0)); DDCOLORKEY key = { 0, 0 }; IDirectDrawSurface7_SetColorKey(spr, DDCKEY_SRCBLT, &key);
    int n = 0; double a = now(); while (now() - a < 1.5) {
        DDBLTFX fx = { .dwSize = sizeof fx }; fx.dwFillColor = value(bpp, 255, 0, 0); RECT r = { 100, 100, 164, 164 }, big = { 200, 100, 328, 228 }; IDirectDrawSurface7_Blt(back, 0, 0, 0, DDBLT_COLORFILL | DDBLT_WAIT, &fx); fill(back, bpp, 0, 0, 50, 50, value(bpp, 0, 0, 255));
        IDirectDrawSurface7_Blt(back, &r, spr, 0, DDBLT_KEYSRC | DDBLT_WAIT, 0); IDirectDrawSurface7_Blt(back, &big, spr, 0, DDBLT_WAIT, 0); IDirectDrawSurface7_Flip(front, 0, DDFLIP_WAIT); n++; pump(); }
    double s = n / (now() - a); say(get(front, bpp, 10, 10) == value(bpp, 0, 0, 255) && get(front, bpp, 60, 60) == value(bpp, 255, 0, 0), "%d x %d, %d bits: written pixels %lx %lx", W, H, bpp, get(front, bpp, 10, 10), get(front, bpp, 60, 60));
    say(get(front, bpp, 132, 132) == value(bpp, 0, 255, 0) && get(front, bpp, 104, 104) == value(bpp, 255, 0, 0), "%d x %d, %d bits: figure without its background %lx %lx", W, H, bpp, get(front, bpp, 132, 132), get(front, bpp, 104, 104));
    say(get(front, bpp, 264, 164) == value(bpp, 0, 255, 0) && get(front, bpp, 204, 104) == 0, "%d x %d, %d bits: larger figure %lx %lx", W, H, bpp, get(front, bpp, 264, 164), get(front, bpp, 204, 104));
    Sleep(300); pump(); DWORD c1 = screen(10, 10), c2 = screen(W - 10, H - 10); say(near_(c1, 0xff, 8) && near_(c2, 0xff0000, 8), "%d x %d, %d bits: on the screen %06lx %06lx; %.0f pictures/s, mode after %.2f s", W, H, bpp, c1, c2, s, t1 - t0);
    if (pal) { PALETTEENTRY e = { 255, 255, 0 }; IDirectDrawPalette_SetEntries(pal, 0, 1, 1, &e); Sleep(300); pump(); c2 = screen(W - 10, H - 10); say(near_(c2, 0xffff00, 8), "%d x %d: another palette %06lx", W, H, c2); }
    HDC dc; if (SUCCEEDED(IDirectDrawSurface7_GetDC(back, &dc))) { SetBkColor(dc, 0); SetTextColor(dc, 0xffffff); TextOutA(dc, 300, 300, "Hello", 5); IDirectDrawSurface7_ReleaseDC(back, dc); } else say(0, "GetDC");
    IDirectDrawSurface7_Release(spr); if (pal) IDirectDrawPalette_Release(pal); IDirectDrawSurface7_Release(front);
}
typedef struct { float x, y, z, rhw; DWORD c; float u, v; } V;
static void three_d(void)
{
    IDirect3D7 *d3; IDirect3DDevice7 *dev; IDirectDrawSurface7 *front, *back, *zb, *tx; DDSURFACEDESC2 d = { .dwSize = sizeof d }; HRESULT hr = IDirectDraw7_SetDisplayMode(dd, 640, 480, 16, 0, 0);
    if (FAILED(hr) || FAILED(IDirectDraw7_QueryInterface(dd, &IID_IDirect3D7, (void **)&d3))) { say(0, "Direct3D 7"); return; }
    d.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT; d.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX | DDSCAPS_3DDEVICE; d.dwBackBufferCount = 1; IDirectDraw7_CreateSurface(dd, &d, &front, 0); DDSCAPS2 cap = { .dwCaps = DDSCAPS_BACKBUFFER }; IDirectDrawSurface7_GetAttachedSurface(front, &cap, &back);
    DDSURFACEDESC2 z = { .dwSize = sizeof z, .dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT, .dwWidth = 640, .dwHeight = 480 }; z.ddsCaps.dwCaps = DDSCAPS_ZBUFFER | DDSCAPS_VIDEOMEMORY; z.ddpfPixelFormat.dwSize = sizeof(DDPIXELFORMAT); z.ddpfPixelFormat.dwFlags = DDPF_ZBUFFER; z.ddpfPixelFormat.dwZBufferBitDepth = 16; z.ddpfPixelFormat.dwZBitMask = 0xffff; hr = IDirectDraw7_CreateSurface(dd, &z, &zb, 0); if (FAILED(hr)) { say(0, "Z buffer 0x%lx", hr); return; }
    IDirectDrawSurface7_AddAttachedSurface(back, zb); hr = IDirect3D7_CreateDevice(d3, &IID_IDirect3DHALDevice, back, &dev); if (FAILED(hr)) { say(0, "Direct3D 7 device 0x%lx", hr); return; }
    D3DVIEWPORT7 vp = { 0, 0, 640, 480, 0, 1 }; IDirect3DDevice7_SetViewport(dev, &vp);
    DDSURFACEDESC2 t = { .dwSize = sizeof t, .dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT, .dwWidth = 64, .dwHeight = 64 }; t.ddsCaps.dwCaps = DDSCAPS_TEXTURE; t.ddsCaps.dwCaps2 = DDSCAPS2_TEXTUREMANAGE; t.ddpfPixelFormat.dwSize = sizeof(DDPIXELFORMAT); t.ddpfPixelFormat.dwFlags = DDPF_RGB; t.ddpfPixelFormat.dwRGBBitCount = 16; t.ddpfPixelFormat.dwRBitMask = 0xf800; t.ddpfPixelFormat.dwGBitMask = 0x7e0; t.ddpfPixelFormat.dwBBitMask = 0x1f; hr = IDirectDraw7_CreateSurface(dd, &t, &tx, 0); if (FAILED(hr)) { say(0, "texture 0x%lx", hr); return; }
    fill(tx, 16, 0, 0, 64, 64, 0xf800); fill(tx, 16, 0, 0, 32, 64, 0x07e0); int n = 0; double a = now();
    while (now() - a < 2) { V v[4] = { { 0, 0, .5f, 1, 0xffffffff, 0, 0 }, { 300, 0, .5f, 1, 0xffffffff, 1, 0 }, { 0, 300, .5f, 1, 0xffffffff, 0, 1 }, { 300, 300, .5f, 1, 0xffffffff, 1, 1 } }, u[4]; for (int i = 0; i < 4; i++) { u[i] = v[i]; u[i].z = .7f; u[i].y += 200; u[i].c = 0xff0000ff; }
        IDirect3DDevice7_Clear(dev, 0, 0, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0x101010, 1, 0); IDirect3DDevice7_BeginScene(dev); IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_LIGHTING, 0); IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_CULLMODE, D3DCULL_NONE); IDirect3DDevice7_SetTexture(dev, 0, tx); IDirect3DDevice7_SetTextureStageState(dev, 0, D3DTSS_COLOROP, D3DTOP_MODULATE);
        IDirect3DDevice7_DrawPrimitive(dev, D3DPT_TRIANGLESTRIP, D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1, v, 4, 0); IDirect3DDevice7_SetTexture(dev, 0, 0); IDirect3DDevice7_DrawPrimitive(dev, D3DPT_TRIANGLESTRIP, D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1, u, 4, 0); IDirect3DDevice7_EndScene(dev); IDirectDrawSurface7_Flip(front, 0, DDFLIP_WAIT); n++; pump(); }
    DWORD g = get(front, 16, 50, 50), r = get(front, 16, 250, 250), b = get(front, 16, 50, 400), k = get(front, 16, 600, 50); say(g == 0x07e0 && r == 0xf800 && b == 0x1f && k == 0x1082, "3D of DirectX 7: %04lx %04lx %04lx %04lx, %.0f pictures/s", g, r, b, k, n / (now() - a));
    Sleep(300); pump(); DWORD c = screen(50, 50); say(near_(c, 0x00ff00, 8), "3D of DirectX 7 on the screen: %06lx", c);
}
int main(void)
{
    WNDCLASSA wc = { .lpfnWndProc = wp, .hInstance = GetModuleHandleA(0), .lpszClassName = "dd" }; RegisterClassA(&wc); w = CreateWindowA("dd", "ddtest", WS_POPUP | WS_VISIBLE, 0, 0, 640, 480, 0, 0, wc.hInstance, 0); double t0 = now();
    HRESULT hr = DirectDrawCreateEx(0, (void **)&dd, &IID_IDirectDraw7, 0); if (FAILED(hr)) { printf("WRONG DirectDraw 0x%lx\n", hr); return 1; } hr = IDirectDraw7_SetCooperativeLevel(dd, w, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN | DDSCL_ALLOWMODEX); if (FAILED(hr)) say(0, "full screen 0x%lx", hr); pump();
    mode(640, 480, 8); mode(640, 480, 16); mode(800, 600, 16); mode(1024, 768, 32); three_d(); IDirectDraw7_RestoreDisplayMode(dd); double t1 = now(); DestroyWindow(w); pump();
    printf("%s: %d right, %d wrong, %.1f s\n", bad ? "DDRAW TEST FAIL" : "DDRAW TEST PASS", ok, bad, t1 - t0); fflush(stdout); return 0;
}
