/* scene9.exe [seconds] [objects] [dynamic draws] [shadow objects] [picture.bmp: keeps picture 50 and ends]: a picture as a Direct3D 9 game of about 2005 to 2010 makes it.
   Small window, small meshes: what counts is the work of the CPU for each call. */
#define COBJMACROS
#include <windows.h>
#include <d3d9.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
static IDirect3D9 *d; static IDirect3DDevice9 *dev;
static double now(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart / f.QuadPart; }
typedef struct { float x, y, z, nx, ny, nz; DWORD c; float u, v; } L; typedef struct { float x, y, z, w; DWORD c; float u, v; } V;
#define FVF_L (D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE | D3DFVF_TEX1)
#define FVF_V (D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1)
typedef HRESULT (WINAPI *ASM)(const char *, UINT, const void *, void *, DWORD, ID3DBlob **, ID3DBlob **);
static ASM assemble; typedef HRESULT (WINAPI *ASM2)(const void *, SIZE_T, const char *, const void *, void *, UINT, ID3DBlob **, ID3DBlob **); static ASM2 assemble2;       /* D3DAssemble: part of Windows itself */
static void keep(IDirect3DSurface9 *bb, const char *name)
{
    IDirect3DSurface9 *m; D3DSURFACE_DESC q; D3DLOCKED_RECT r; IDirect3DSurface9_GetDesc(bb, &q); if (FAILED(IDirect3DDevice9_CreateOffscreenPlainSurface(dev, q.Width, q.Height, q.Format, D3DPOOL_SYSTEMMEM, &m, 0)) || FAILED(IDirect3DDevice9_GetRenderTargetData(dev, bb, m)) || FAILED(IDirect3DSurface9_LockRect(m, &r, 0, D3DLOCK_READONLY))) { printf("no picture\n"); return; }
    FILE *f = fopen(name, "wb"); int row = q.Width * 4; BITMAPFILEHEADER h = { 0x4d42, 54 + row * q.Height, 0, 0, 54 }; BITMAPINFOHEADER b = { 40, q.Width, -(LONG)q.Height, 1, 32 }; fwrite(&h, 14, 1, f); fwrite(&b, 40, 1, f); for (UINT y = 0; y < q.Height; y++) fwrite((char *)r.pBits + y * r.Pitch, row, 1, f); fclose(f); printf("picture kept\n");
}
static void *shader(const char *src, int pixel)
{
    ID3DBlob *b = 0, *e = 0; void *r = 0; HRESULT hr = assemble ? assemble(src, strlen(src), 0, 0, 0, &b, &e) : assemble2(src, strlen(src), 0, 0, 0, 0, &b, &e);
    if (FAILED(hr) || !b) { const char *w = e ? (char *)ID3D10Blob_GetBufferPointer(e) : "?"; if (strstr(w, "error")) w = strstr(w, "error"); printf("assembler: %.300s\n", w); exit(1); }
    hr = pixel ? IDirect3DDevice9_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(b), (IDirect3DPixelShader9 **)&r) : IDirect3DDevice9_CreateVertexShader(dev, ID3D10Blob_GetBufferPointer(b), (IDirect3DVertexShader9 **)&r);
    if (FAILED(hr)) { printf("shader 0x%lx\n", hr); exit(1); } return r;
}
#define NS 12
#define NM 100
#define NT 40
static IDirect3DVertexShader9 *vs[NS]; static IDirect3DPixelShader9 *ps[NS]; static IDirect3DVertexBuffer9 *vb[NM], *dyn; static IDirect3DIndexBuffer9 *ib[NM]; static IDirect3DTexture9 *tx[NT];
int main(int n, char **a)
{
    int secs = n > 1 ? atoi(a[1]) : 20, objs = n > 2 ? atoi(a[2]) : 1000, dyns = n > 3 ? atoi(a[3]) : 100, shad = n > 4 ? atoi(a[4]) : 300; char s[1200];
    HWND w = CreateWindowA("static", "scene9", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 340, 280, 0, 0, 0, 0); d = Direct3DCreate9(D3D_SDK_VERSION);
    D3DPRESENT_PARAMETERS p = { .BackBufferWidth = 320, .BackBufferHeight = 240, .BackBufferFormat = D3DFMT_X8R8G8B8, .BackBufferCount = 1, .SwapEffect = D3DSWAPEFFECT_DISCARD, .hDeviceWindow = w, .Windowed = 1, .EnableAutoDepthStencil = 1, .AutoDepthStencilFormat = D3DFMT_D24S8, .PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE };
    HRESULT hr = IDirect3D9_CreateDevice(d, 0, D3DDEVTYPE_HAL, w, D3DCREATE_HARDWARE_VERTEXPROCESSING, &p, &dev); if (FAILED(hr)) { printf("no device 0x%lx\n", hr); return 1; }
    HMODULE x = LoadLibraryA("d3dx9_43.dll"); assemble = x ? (ASM)GetProcAddress(x, "D3DXAssembleShader") : 0; if (!assemble && (x = LoadLibraryA("d3dcompiler_47.dll"))) assemble2 = (ASM2)GetProcAddress(x, "D3DAssemble"); if (!assemble && !assemble2) { printf("no assembler\n"); return 1; }
    for (int i = 0; i < NS; i++) {
        sprintf(s, "vs_2_0\ndef c60, 0.5, 1, 0, %d\ndcl_position v0\ndcl_normal v1\ndcl_color v2\ndcl_texcoord v3\nm4x4 oPos, v0, c0\nm3x3 r0.xyz, v1, c4\nnrm r1.xyz, r0\ndp3 r2.x, r1, c8\nmax r2.x, r2.x, c60.z\nmul r3, r2.x, c9\nadd r3, r3, c10\nmul oD0, v2, r3\nmov oT0.xy, v3\nmul oT1.xy, v3, c11\nm4x4 oT2, v0, c12\n", i + 1); vs[i] = shader(s, 0);
        sprintf(s, "ps_2_0\ndef c30, 0.5, 1, 0, 0.%d\ndcl t0.xy\ndcl t1.xy\ndcl v0\ndcl_2d s0\ndcl_2d s1\ntexld r0, t0, s0\ntexld r1, t1, s1\nmul r0, r0, v0\nmul r0, r0, c0\nadd r0, r0, c1\nmad r0.xyz, r1, c2, r0\nmov r0.w, c30.y\nmov oC0, r0\n", i + 1); ps[i] = shader(s, 1);
    }
    for (int m = 0; m < NM; m++) { L *v; WORD *q; IDirect3DDevice9_CreateVertexBuffer(dev, 64 * sizeof(L), D3DUSAGE_WRITEONLY, FVF_L, D3DPOOL_MANAGED, &vb[m], 0); IDirect3DVertexBuffer9_Lock(vb[m], 0, 0, (void **)&v, 0);
        for (int i = 0; i < 64; i++) { float r = .02f + .01f * (m % 7), b = i * .4f; v[i] = (L){ r * cosf(b), r * sinf(b), .001f * i, 0, 0, -1, 0xffffffff, (i % 8) / 8.f, (i / 8) / 8.f }; } IDirect3DVertexBuffer9_Unlock(vb[m]);
        IDirect3DDevice9_CreateIndexBuffer(dev, 192, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED, &ib[m], 0); IDirect3DIndexBuffer9_Lock(ib[m], 0, 0, (void **)&q, 0); for (int i = 0; i < 96; i++) q[i] = i % 3 + i / 3; IDirect3DIndexBuffer9_Unlock(ib[m]); }
    IDirect3DDevice9_CreateVertexBuffer(dev, 65536, D3DUSAGE_WRITEONLY | D3DUSAGE_DYNAMIC, FVF_V, D3DPOOL_DEFAULT, &dyn, 0);
    for (int t = 0; t < NT; t++) { D3DLOCKED_RECT r; IDirect3DDevice9_CreateTexture(dev, 64, 64, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tx[t], 0); for (DWORD l = 0; l < IDirect3DTexture9_GetLevelCount(tx[t]); l++) { int e = max(64 >> l, 1); IDirect3DTexture9_LockRect(tx[t], l, &r, 0, 0); for (int y = 0; y < e; y++) for (int k = 0; k < e; k++) ((DWORD *)((char *)r.pBits + y * r.Pitch))[k] = 0xff000000 | (t * 5 + k * 3) << 16 | (y * 3 & 255) << 8 | (t * 37 & 255); IDirect3DTexture9_UnlockRect(tx[t], l); } }
    IDirect3DTexture9 *st = 0; IDirect3DSurface9 *ss = 0, *sz = 0, *bb, *zz; IDirect3DDevice9_CreateTexture(dev, 256, 256, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &st, 0); IDirect3DTexture9_GetSurfaceLevel(st, 0, &ss); IDirect3DDevice9_CreateDepthStencilSurface(dev, 256, 256, D3DFMT_D24S8, 0, 0, 1, &sz, 0);
    IDirect3DDevice9_GetRenderTarget(dev, 0, &bb); IDirect3DDevice9_GetDepthStencilSurface(dev, &zz);
    for (int i = 0; i < 2; i++) { IDirect3DDevice9_SetSamplerState(dev, i, D3DSAMP_MINFILTER, D3DTEXF_LINEAR); IDirect3DDevice9_SetSamplerState(dev, i, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); IDirect3DDevice9_SetSamplerState(dev, i, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR); }
    printf("scene: %d objects, %d dynamic draws, %d for the shadow\nREADY\n", objs, dyns, shad); fflush(stdout);
    double t0 = now(), tl = t0; int frames = 0, dp = 0, lastf = 0; float c[64]; MSG msg;
    while (now() - t0 < secs) {
        while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
        float ang = frames * .02f; IDirect3DDevice9_BeginScene(dev);
        for (int pass = shad ? 0 : 1; pass < 2; pass++) {
            IDirect3DDevice9_SetRenderTarget(dev, 0, pass ? bb : ss); IDirect3DDevice9_SetDepthStencilSurface(dev, pass ? zz : sz); IDirect3DDevice9_Clear(dev, 0, 0, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0xff203040, 1, 0);
            IDirect3DDevice9_SetFVF(dev, FVF_L); int count = pass ? objs : shad, ls = -1, lt = -1;
            for (int i = 0; i < count; i++) {
                int sh = pass ? i / 16 % NS : 0, t = pass ? i / 4 % NT : 0, m = i * 7 % NM; float fx = (i % 40) / 20.f - .97f, fy = (i / 40 % 25) / 12.5f - .95f, cs = cosf(ang + i), sn = sinf(ang + i);
                if (sh != ls) { IDirect3DDevice9_SetVertexShader(dev, vs[sh]); IDirect3DDevice9_SetPixelShader(dev, ps[sh]); IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHABLENDENABLE, sh % 3 == 2); IDirect3DDevice9_SetRenderState(dev, D3DRS_SRCBLEND, D3DBLEND_SRCALPHA); IDirect3DDevice9_SetRenderState(dev, D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA); IDirect3DDevice9_SetRenderState(dev, D3DRS_ZWRITEENABLE, sh % 3 != 2); IDirect3DDevice9_SetRenderState(dev, D3DRS_CULLMODE, D3DCULL_NONE); IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHATESTENABLE, sh % 5 == 4); ls = sh; }
                if (t != lt) { IDirect3DDevice9_SetTexture(dev, 0, (void *)tx[t]); IDirect3DDevice9_SetTexture(dev, 1, (void *)tx[(t + 9) % NT]); lt = t; }
                float wvp[16] = { cs, -sn, 0, fx, sn, cs, 0, fy, 0, 0, 1, .1f + i * .0005f, 0, 0, 0, 1 }; memcpy(c, wvp, 64); memcpy(c + 16, wvp, 48); IDirect3DDevice9_SetVertexShaderConstantF(dev, 0, c, 4); IDirect3DDevice9_SetVertexShaderConstantF(dev, 4, c + 16, 3);
                float li[16] = { 0, 0, -1, 0, .8f, .8f, .8f, 1, .2f, .2f, .3f, 1, 2, 2, 1, 1 }; IDirect3DDevice9_SetVertexShaderConstantF(dev, 8, li, 4); IDirect3DDevice9_SetVertexShaderConstantF(dev, 12, wvp, 4); float pc[12] = { 1, 1, 1, 1, 0, .1f * (i % 5), 0, 0, .2f, .2f, .2f, 0 }; IDirect3DDevice9_SetPixelShaderConstantF(dev, 0, pc, 3);
                IDirect3DDevice9_SetStreamSource(dev, 0, vb[m], 0, sizeof(L)); IDirect3DDevice9_SetIndices(dev, ib[m]); IDirect3DDevice9_DrawIndexedPrimitive(dev, D3DPT_TRIANGLELIST, 0, 0, 64, 0, 32);
            }
        }
        IDirect3DDevice9_SetVertexShader(dev, 0); IDirect3DDevice9_SetPixelShader(dev, 0); IDirect3DDevice9_SetFVF(dev, FVF_V); IDirect3DDevice9_SetStreamSource(dev, 0, dyn, 0, sizeof(V)); IDirect3DDevice9_SetRenderState(dev, D3DRS_ZENABLE, 0);
        for (int i = 0; i < dyns; i++) { V *v; int need = 6 * 8; if ((dp + need) * sizeof(V) > 65536) dp = 0; IDirect3DVertexBuffer9_Lock(dyn, dp * sizeof(V), need * sizeof(V), (void **)&v, dp ? D3DLOCK_NOOVERWRITE : D3DLOCK_DISCARD); for (int k = 0; k < need; k++) v[k] = (V){ (i % 20) * 16 + (k & 1) * 8, (i / 20) * 10 + (k >> 1 & 1) * 8, .5f, 1, 0xffffffff, k & 1, k >> 1 & 1 }; IDirect3DVertexBuffer9_Unlock(dyn); IDirect3DDevice9_SetTexture(dev, 0, (void *)tx[i % NT]); IDirect3DDevice9_DrawPrimitive(dev, D3DPT_TRIANGLELIST, dp, need / 3); dp += need; }
        IDirect3DDevice9_SetRenderState(dev, D3DRS_ZENABLE, 1); IDirect3DDevice9_EndScene(dev); if (n > 5 && frames == 50) { keep(bb, a[5]); return 0; } IDirect3DDevice9_Present(dev, 0, 0, 0, 0); frames++;
        if (now() - tl >= 5) { printf("%.1f s: %.2f ms per picture\n", now() - t0, 1000 * (now() - tl) / (frames - lastf)); fflush(stdout); tl = now(); lastf = frames; }
    }
    printf("END %d pictures\n", frames); return 0;
}
