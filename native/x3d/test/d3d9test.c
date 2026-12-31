/* d3d9test.exe: what games of about 2000 to 2010 need from Direct3D 9, one line for each thing: OK, WRONG or "no". */
#define COBJMACROS
#include <windows.h>
#include <d3d9.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <math.h>
static IDirect3D9 *d; static IDirect3DDevice9 *dev; static int ok, bad;
static double now(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart / f.QuadPart; }
typedef struct { float x, y, z, w; DWORD c; float u, v; } V; typedef struct { float x, y, z, nx, ny, nz; DWORD c; float u, v; } L;
#define FVF_V (D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1)
#define FVF_L (D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE | D3DFVF_TEX1)
static DWORD px(int x, int y)
{
    IDirect3DSurface9 *rt, *s; D3DSURFACE_DESC sd; D3DLOCKED_RECT r; DWORD c = 0xdeadbeef;
    IDirect3DDevice9_GetRenderTarget(dev, 0, &rt); IDirect3DSurface9_GetDesc(rt, &sd);
    if (SUCCEEDED(IDirect3DDevice9_CreateOffscreenPlainSurface(dev, sd.Width, sd.Height, sd.Format, D3DPOOL_SYSTEMMEM, &s, 0))) {
        if (SUCCEEDED(IDirect3DDevice9_GetRenderTargetData(dev, rt, s)) && SUCCEEDED(IDirect3DSurface9_LockRect(s, &r, 0, D3DLOCK_READONLY))) { c = *(DWORD *)((char *)r.pBits + y * r.Pitch + x * 4); IDirect3DSurface9_UnlockRect(s); }
        IDirect3DSurface9_Release(s); }
    IDirect3DSurface9_Release(rt); return c & 0xffffff;
}
static void check(const char *what, int x, int y, DWORD want, int tol)
{
    DWORD c = px(x, y); int e = 0; for (int i = 0; i < 24; i += 8) { int k = abs((int)(c >> i & 255) - (int)(want >> i & 255)); e = k > e ? k : e; }
    if (e > tol) { bad++; printf("WRONG %s: %06lx, should be %06lx\n", what, c, want); } else { ok++; printf("OK    %s\n", what); } fflush(stdout);
}
static void quad(float x, float y, float w, float h, float z, DWORD c)
{
    V v[4] = { { x - .5f, y - .5f, z, 1, c, 0, 0 }, { x + w - .5f, y - .5f, z, 1, c, 1, 0 }, { x - .5f, y + h - .5f, z, 1, c, 0, 1 }, { x + w - .5f, y + h - .5f, z, 1, c, 1, 1 } };
    IDirect3DDevice9_SetFVF(dev, FVF_V); IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, v, sizeof *v);
}
static const struct { const char *n; D3DFORMAT f; int bytes, block; } F[] = {
    { "A8R8G8B8", D3DFMT_A8R8G8B8, 4, 0 }, { "X8R8G8B8", D3DFMT_X8R8G8B8, 4, 0 }, { "R5G6B5", D3DFMT_R5G6B5, 2, 0 }, { "A1R5G5B5", D3DFMT_A1R5G5B5, 2, 0 }, { "X1R5G5B5", D3DFMT_X1R5G5B5, 2, 0 }, { "A4R4G4B4", D3DFMT_A4R4G4B4, 2, 0 },
    { "L8", D3DFMT_L8, 1, 0 }, { "A8L8", D3DFMT_A8L8, 2, 0 }, { "A8", D3DFMT_A8, 1, 0 }, { "DXT1", D3DFMT_DXT1, 8, 1 }, { "DXT2", D3DFMT_DXT2, 16, 1 }, { "DXT3", D3DFMT_DXT3, 16, 1 }, { "DXT4", D3DFMT_DXT4, 16, 1 }, { "DXT5", D3DFMT_DXT5, 16, 1 },
    { "V8U8", D3DFMT_V8U8, 2, 0 }, { "Q8W8V8U8", D3DFMT_Q8W8V8U8, 4, 0 }, { "G16R16", D3DFMT_G16R16, 4, 0 }, { "A16B16G16R16F", D3DFMT_A16B16G16R16F, 8, 0 }, { "R32F", D3DFMT_R32F, 4, 0 }, { "ATI2", (D3DFORMAT)MAKEFOURCC('A','T','I','2'), 16, 1 }, { "UYVY", D3DFMT_UYVY, 2, 0 }, { "YUY2", D3DFMT_YUY2, 2, 0 }, { "P8", D3DFMT_P8, 1, 0 } };
/* colour number l: 0 red, 1 green, 2 blue ... */
static void put(unsigned char *p, D3DFORMAT f, int l)
{
    static const DWORD c8[3] = { 0xffff0000, 0xff00ff00, 0xff0000ff }; WORD c5 = l == 0 ? 0xf800 : l == 1 ? 0x07e0 : 0x001f; int i = 0;
    switch ((int)f) {
    case D3DFMT_A8R8G8B8: case D3DFMT_X8R8G8B8: *(DWORD *)p = c8[l]; break; case D3DFMT_R5G6B5: *(WORD *)p = c5; break;
    case D3DFMT_A1R5G5B5: case D3DFMT_X1R5G5B5: *(WORD *)p = 0x8000 | (l == 0 ? 0x7c00 : l == 1 ? 0x03e0 : 0x001f); break; case D3DFMT_A4R4G4B4: *(WORD *)p = 0xf000 | (l == 0 ? 0xf00 : l == 1 ? 0xf0 : 0xf); break;
    case D3DFMT_DXT2: case D3DFMT_DXT3: memset(p, 0xff, 8); i = 8; goto b; case D3DFMT_DXT4: case D3DFMT_DXT5: p[0] = 0xff; memset(p + 1, 0, 7); i = 8; goto b;
    case D3DFMT_DXT1: b: *(WORD *)(p + i) = c5; *(WORD *)(p + i + 2) = 0; memset(p + i + 4, 0, 4); break; }
}
static IDirect3DTexture9 *tex(D3DFORMAT f, int w, int h, int bytes, int block, D3DPOOL pool)
{
    IDirect3DTexture9 *t = 0; D3DLOCKED_RECT r;
    if (FAILED(IDirect3DDevice9_CreateTexture(dev, w, h, 0, 0, f, pool, &t, 0))) return 0;
    for (DWORD l = 0; l < IDirect3DTexture9_GetLevelCount(t); l++) { int lw = max(w >> l, 1), lh = max(h >> l, 1); if (block) { lw = (lw + 3) / 4; lh = (lh + 3) / 4; }
        if (FAILED(IDirect3DTexture9_LockRect(t, l, &r, 0, 0))) { IDirect3DTexture9_Release(t); return 0; }
        for (int y = 0; y < lh; y++) for (int x = 0; x < lw; x++) put((unsigned char *)r.pBits + y * r.Pitch + x * bytes, f, l % 3); IDirect3DTexture9_UnlockRect(t, l); }
    return t;
}
static void state(void)
{
    IDirect3DDevice9_SetRenderState(dev, D3DRS_LIGHTING, 0); IDirect3DDevice9_SetRenderState(dev, D3DRS_ZENABLE, 0); IDirect3DDevice9_SetRenderState(dev, D3DRS_CULLMODE, D3DCULL_NONE); IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHABLENDENABLE, 0);
    IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_COLOROP, D3DTOP_MODULATE); IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    IDirect3DDevice9_SetSamplerState(dev, 0, D3DSAMP_MINFILTER, D3DTEXF_POINT); IDirect3DDevice9_SetSamplerState(dev, 0, D3DSAMP_MAGFILTER, D3DTEXF_POINT); IDirect3DDevice9_SetSamplerState(dev, 0, D3DSAMP_MIPFILTER, D3DTEXF_POINT);
}
static void clear(DWORD c) { IDirect3DDevice9_Clear(dev, 0, 0, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, c, 1, 0); }
typedef HRESULT (WINAPI *ASM)(const char *, UINT, const void *, void *, DWORD, ID3DBlob **, ID3DBlob **);
static ASM assemble;
typedef HRESULT (WINAPI *ASM2)(const void *, SIZE_T, const char *, const void *, void *, UINT, ID3DBlob **, ID3DBlob **);        /* D3DAssemble: part of Windows itself */
static ASM2 assemble2;
static void *shader(const char *src, int pixel)
{
    ID3DBlob *b = 0, *e = 0; void *r = 0;
    HRESULT hr = assemble ? assemble(src, strlen(src), 0, 0, 0, &b, &e) : assemble2(src, strlen(src), 0, 0, 0, 0, &b, &e);
    if (FAILED(hr) || !b) { const char *w = e ? (char *)ID3D10Blob_GetBufferPointer(e) : "?"; if (strstr(w, "error")) w = strstr(w, "error"); printf("no    assembler: %.250s\n", w); return 0; }
    hr = pixel ? IDirect3DDevice9_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(b), (IDirect3DPixelShader9 **)&r) : IDirect3DDevice9_CreateVertexShader(dev, ID3D10Blob_GetBufferPointer(b), (IDirect3DVertexShader9 **)&r);
    if (FAILED(hr)) { bad++; printf("WRONG shader not accepted 0x%lx: %.20s\n", hr, src); return 0; }
    return r;
}
static const char VS11[] = "vs_1_1\ndcl_position v0\ndcl_normal v1\ndcl_color v2\ndcl_texcoord v3\nm4x4 oPos, v0, c0\ndp3 r0, v1, c5\nmul oD0, v2, r0.xxxx\nmov oT0.xy, v3\nmov oT1.xy, v3\n";
/* like the bones of a figure: constants chosen by a register */
static const char VS11A[] = "vs_1_1\ndcl_position v0\ndcl_normal v1\ndcl_color v2\ndcl_texcoord v3\nmov a0.x, v3.x\nadd r1, v0, c[a0.x + 60]\nm4x4 oPos, r1, c0\nmov oD0, v2\nmov oT0.xy, v3\n";
static const char VS20[] = "vs_2_0\ndef c20, 0.5, 1, 0, 2\ndcl_position v0\ndcl_normal v1\ndcl_color v2\ndcl_texcoord v3\nm4x4 oPos, v0, c0\nnrm r0.xyz, v1\ndp3 r0.x, r0, c5\nmax r0.x, r0.x, c20.z\npow r1.x, r0.x, c20.w\nmul oD0, v2, r1.x\nmov oT0, v3\nmov oT1, v3\n";
static const char VS30[] = "vs_3_0\ndcl_position v0\ndcl_normal v1\ndcl_color v2\ndcl_texcoord v3\ndcl_position o0\ndcl_color o1\ndcl_texcoord o2.xy\ndcl_texcoord5 o3\nm4x4 o0, v0, c0\ndp3 r0.x, v1, c5\nmul o1, v2, r0.x\nmov o2.xy, v3\nmov o3, v0\n";
static const char VS30T[] = "vs_3_0\ndef c20, 0.5, 0.5, 0, 0\ndcl_position v0\ndcl_normal v1\ndcl_color v2\ndcl_texcoord v3\ndcl_2d s0\ndcl_position o0\ndcl_color o1\ndcl_texcoord o2.xy\ndcl_texcoord5 o3\nm4x4 o0, v0, c0\ntexldl r0, c20, s0\nmov o1, r0\nmov o2.xy, v3\nmov o3, v0\n";
static const char PS11[] = "ps_1_1\ndef c1, 1, 1, 1, 1\ntex t0\nmul r0, t0, v0\nmul r0, r0, c0\n";
static const char PS11B[] = "ps_1_1\ntex t0\ntex t1\nlrp r0, c0, t0, t1\n";
static const char PS14[] = "ps_1_4\ntexld r0, t0\ntexcrd r1.xyz, t1\nphase\ntexld r1, r1\nmul r0, r1, v0\nmul r0, r0, c0\n";
static const char PS20[] = "ps_2_0\ndef c1, 0.01, 0.5, -0.5, 0\ndcl t0.xy\ndcl v0\ndcl_2d s0\nadd r1.xy, t0, c1.x\ntexld r2, t0, s0\ntexld r1, r1, s0\nlrp r0, c1.y, r1, r2\nadd r3.x, t0.x, c1.z\nmov r4, r0\nmov r4.x, r0.z\nmov r4.z, r0.x\ncmp r0, r3.x, r4, r0\nmul r0, r0, v0\nmul r0, r0, c0\nmov oC0, r0\n";
static const char PS30[] = "ps_3_0\ndef c1, 0.25, 0.5, 0, 0.01\ndefi i0, 4, 0, 0, 0\ndcl_texcoord v0.xy\ndcl_color v1\ndcl_2d s0\nmov r0, c1.z\nmov r1, c1.z\nmov r1.xy, v0\nrep i0\ntexldl r2, r1, s0\nmad r0, r2, c1.x, r0\nadd r1.xy, r1, c1.w\nendrep\nif_gt v0.x, c1.y\nmov r3, r0\nmov r0.x, r3.z\nmov r0.z, r3.x\nendif\nmul r0, r0, v1\nmul oC0, r0, c0\n";
/* the place on the screen, the front side, and a pixel that is thrown away */
static const char PS30P[] = "ps_3_0\ndef c1, 0.0015625, 0.0020833333, 0, 1\ndcl vPos.xy\ndcl_texcoord v0.xy\nmov r0, c1.zzzw\nmul r0.xy, vPos, c1\nadd r1, v0.x, -c1.y\nmov r0.z, c1.z\ntexkill r1\nmov oC0, r0\n";
static void pair(const char *n1, const char *vsrc, const char *psrc, DWORD left, DWORD right, int tol)
{
    IDirect3DVertexShader9 *vs = shader(vsrc, 0); IDirect3DPixelShader9 *ps = shader(psrc, 1); char n[100];
    float m[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, .5f, .5f, 0, 0, 0, 1 }, k[4] = { 1, 1, .5f, 1 }, l[4] = { 0, 0, -1, 0 }, add[8] = { 0, 0, 0, 0, .25f, 0, 0, 0 };
    if (!vs || !ps) return;
    IDirect3DTexture9 *t = tex(D3DFMT_DXT1, 64, 64, 8, 1, D3DPOOL_MANAGED); if (!t) t = tex(D3DFMT_A8R8G8B8, 64, 64, 4, 0, D3DPOOL_MANAGED);
    L q[4] = { { -.5f, .5f, 0, 0, 0, -1, 0xffffffff, 0, 0 }, { .5f, .5f, 0, 0, 0, -1, 0xffffffff, 1, 0 }, { -.5f, -.5f, 0, 0, 0, -1, 0xffffffff, 0, 1 }, { .5f, -.5f, 0, 0, 0, -1, 0xffffffff, 1, 1 } };
    clear(0xff202020); for (int i = 0; i < 2; i++) { IDirect3DDevice9_SetTexture(dev, i, (void *)t); IDirect3DDevice9_SetSamplerState(dev, i, D3DSAMP_MIPFILTER, D3DTEXF_NONE); } IDirect3DDevice9_SetTexture(dev, D3DVERTEXTEXTURESAMPLER0, (void *)t);
    IDirect3DDevice9_SetVertexShader(dev, vs); IDirect3DDevice9_SetPixelShader(dev, ps); IDirect3DDevice9_SetVertexShaderConstantF(dev, 0, m, 4); IDirect3DDevice9_SetVertexShaderConstantF(dev, 5, l, 1); IDirect3DDevice9_SetVertexShaderConstantF(dev, 60, add, 2); IDirect3DDevice9_SetPixelShaderConstantF(dev, 0, k, 1);
    IDirect3DDevice9_SetFVF(dev, FVF_L); IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, q, sizeof *q); IDirect3DDevice9_SetVertexShader(dev, 0); IDirect3DDevice9_SetPixelShader(dev, 0);
    sprintf(n, "shaders %s, left", n1); check(n, 240, 240, left, tol); sprintf(n, "shaders %s, right", n1); check(n, 400, 240, right, tol); if (vsrc == VS11A) check("shaders 1.1, moved edge", 520, 240, 0xff0000, 3);
    for (int i = 0; i < 2; i++) IDirect3DDevice9_SetTexture(dev, i, 0); IDirect3DDevice9_SetTexture(dev, D3DVERTEXTEXTURESAMPLER0, 0); state(); IDirect3DTexture9_Release(t); IDirect3DVertexShader9_Release(vs); IDirect3DPixelShader9_Release(ps);
}
static void shaders(void)
{
    HMODULE x = LoadLibraryA("d3dx9_43.dll"); if (!x) x = LoadLibraryA("d3dx9_36.dll"); assemble = x ? (ASM)GetProcAddress(x, "D3DXAssembleShader") : 0;
    if (!assemble && (x = LoadLibraryA("d3dcompiler_47.dll"))) assemble2 = (ASM2)GetProcAddress(x, "D3DAssemble");
    if (!assemble && !assemble2) { printf("no    d3dx9 to assemble shaders\n"); return; }
    pair("1.1", VS11, PS11, 0xff0000, 0xff0000, 3); pair("1.1 with two textures", VS11, PS11B, 0xff0000, 0xff0000, 3); pair("1.1, chosen constants", VS11A, PS11, 0xff0000, 0xff0000, 3); pair("1.4", VS11, PS14, 0xff0000, 0xff0000, 3);
    pair("2.0", VS20, PS20, 0xff0000, 0x000080, 3); pair("3.0 with a loop", VS30, PS30, 0xff0000, 0x000080, 3); pair("3.0, texture in the vertex shader", VS30T, PS30, 0xff0000, 0x000000, 3); pair("3.0, place on the screen", VS30, PS30P, 0x608000, 0xa08000, 3);
}
/* more that games use: several targets, shadows by a depth texture, visibility, many copies in one call, sRGB, clip planes ... */
static void more(void)
{
    IDirect3DSurface9 *bb, *s[2]; IDirect3DTexture9 *t[2] = { 0 }; IDirect3DDevice9_GetRenderTarget(dev, 0, &bb); IDirect3DPixelShader9 *ps = shader("ps_2_0\ndef c1, 1, 0, 0, 1\ndef c2, 0, 1, 0, 1\nmov oC0, c1\nmov oC1, c2\n", 1); IDirect3DVertexShader9 *vs = shader(VS20, 0);
    float m[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, .5f, .5f, 0, 0, 0, 1 }, l[4] = { 0, 0, -1, 0 }; L q[4] = { { -1, 1, 0, 0, 0, -1, 0xffffffff, 0, 0 }, { 1, 1, 0, 0, 0, -1, 0xffffffff, 1, 0 }, { -1, -1, 0, 0, 0, -1, 0xffffffff, 0, 1 }, { 1, -1, 0, 0, 0, -1, 0xffffffff, 1, 1 } };
    if (ps && vs) {
        for (int i = 0; i < 2; i++) { IDirect3DDevice9_CreateTexture(dev, 64, 64, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &t[i], 0); IDirect3DTexture9_GetSurfaceLevel(t[i], 0, &s[i]); IDirect3DDevice9_SetRenderTarget(dev, i, s[i]); }
        IDirect3DDevice9_SetVertexShader(dev, vs); IDirect3DDevice9_SetPixelShader(dev, ps); IDirect3DDevice9_SetVertexShaderConstantF(dev, 0, m, 4); IDirect3DDevice9_SetVertexShaderConstantF(dev, 5, l, 1); IDirect3DDevice9_SetFVF(dev, FVF_L); IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, q, sizeof *q);
        IDirect3DDevice9_SetVertexShader(dev, 0); IDirect3DDevice9_SetPixelShader(dev, 0); IDirect3DDevice9_SetRenderTarget(dev, 1, 0); IDirect3DDevice9_SetRenderTarget(dev, 0, bb); clear(0xff000000);
        IDirect3DDevice9_SetTexture(dev, 0, (void *)t[0]); quad(0, 0, 100, 100, .5f, 0xffffffff); IDirect3DDevice9_SetTexture(dev, 0, (void *)t[1]); quad(100, 0, 100, 100, .5f, 0xffffffff); IDirect3DDevice9_SetTexture(dev, 0, 0); check("two targets, first", 50, 50, 0xff0000, 1); check("two targets, second", 150, 50, 0x00ff00, 1); }
    IDirect3DQuery9 *oq; if (SUCCEEDED(IDirect3DDevice9_CreateQuery(dev, D3DQUERYTYPE_OCCLUSION, &oq))) { DWORD n = 0; HRESULT hr; double a = now(); IDirect3DQuery9_Issue(oq, D3DISSUE_BEGIN); quad(0, 0, 50, 20, .5f, 0xffffffff); IDirect3DQuery9_Issue(oq, D3DISSUE_END); while ((hr = IDirect3DQuery9_GetData(oq, &n, 4, D3DGETDATA_FLUSH)) == S_FALSE && now() - a < 3) Sleep(1); if (hr == S_OK && n > 0) { ok++; printf("OK    visible pixels: %lu (1000)\n", n); } else { bad++; printf("WRONG visible pixels: %lu, 0x%lx\n", n, hr); } }
    /* 100 copies in one call */
    IDirect3DVertexShader9 *vi = shader("vs_3_0\ndcl_position v0\ndcl_texcoord v1\ndcl_position o0\ndcl_color o1\nmov r1, v1\nadd r0, v0, r1\nmov r0.zw, c6\nmov o0, r0\nmov o1, c7\n", 0); IDirect3DPixelShader9 *pi = shader("ps_3_0\ndcl_color v0\nmov oC0, v0\n", 1);
    static const D3DVERTEXELEMENT9 el[] = { { 0, 0, D3DDECLTYPE_FLOAT3, 0, D3DDECLUSAGE_POSITION, 0 }, { 1, 0, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_TEXCOORD, 0 }, D3DDECL_END() }; IDirect3DVertexDeclaration9 *vd; IDirect3DVertexBuffer9 *b0, *b1; IDirect3DIndexBuffer9 *ib; float *f; WORD *ix; float c6[8] = { 0, 0, .5f, 1, 0, 1, 1, 1 };
    if (vi && pi) { IDirect3DDevice9_CreateVertexDeclaration(dev, el, &vd); IDirect3DDevice9_CreateVertexBuffer(dev, 48, 0, 0, D3DPOOL_MANAGED, &b0, 0); IDirect3DDevice9_CreateVertexBuffer(dev, 1600, 0, 0, D3DPOOL_MANAGED, &b1, 0); IDirect3DDevice9_CreateIndexBuffer(dev, 12, 0, D3DFMT_INDEX16, D3DPOOL_MANAGED, &ib, 0);
        IDirect3DVertexBuffer9_Lock(b0, 0, 0, (void **)&f, 0); static const float c0[12] = { 0, 0, 0, .1f, 0, 0, 0, -.1f, 0, .1f, -.1f, 0 }; memcpy(f, c0, 48); IDirect3DVertexBuffer9_Unlock(b0); IDirect3DVertexBuffer9_Lock(b1, 0, 0, (void **)&f, 0); for (int i = 0; i < 100; i++) { f[i * 4] = -1 + (i % 10) * .2f; f[i * 4 + 1] = 1 - (i / 10) * .2f; f[i * 4 + 2] = f[i * 4 + 3] = 0; } IDirect3DVertexBuffer9_Unlock(b1);
        IDirect3DIndexBuffer9_Lock(ib, 0, 0, (void **)&ix, 0); static const WORD i0[6] = { 0, 1, 2, 2, 1, 3 }; memcpy(ix, i0, 12); IDirect3DIndexBuffer9_Unlock(ib); clear(0xff000000);
        IDirect3DDevice9_SetVertexDeclaration(dev, vd); IDirect3DDevice9_SetStreamSource(dev, 0, b0, 0, 12); IDirect3DDevice9_SetStreamSource(dev, 1, b1, 0, 16); IDirect3DDevice9_SetStreamSourceFreq(dev, 0, D3DSTREAMSOURCE_INDEXEDDATA | 100); IDirect3DDevice9_SetStreamSourceFreq(dev, 1, D3DSTREAMSOURCE_INSTANCEDATA | 1); IDirect3DDevice9_SetIndices(dev, ib); IDirect3DDevice9_SetVertexShader(dev, vi); IDirect3DDevice9_SetPixelShader(dev, pi); IDirect3DDevice9_SetVertexShaderConstantF(dev, 6, c6, 2); IDirect3DDevice9_DrawIndexedPrimitive(dev, D3DPT_TRIANGLELIST, 0, 0, 4, 0, 2);
        IDirect3DDevice9_SetStreamSourceFreq(dev, 0, 1); IDirect3DDevice9_SetStreamSourceFreq(dev, 1, 1); IDirect3DDevice9_SetVertexShader(dev, 0); IDirect3DDevice9_SetPixelShader(dev, 0); check("100 copies in one call, last", 640 * 9 / 10 + 10, 480 * 9 / 10 + 10, 0x00ffff, 1); check("100 copies in one call, between", 640 * 9 / 10 - 10, 480 * 9 / 10 - 10, 0, 1); }
    IDirect3DDevice9_SetRenderState(dev, D3DRS_SRGBWRITEENABLE, 1); clear(0xff000000); quad(0, 0, 100, 100, .5f, 0xff808080); IDirect3DDevice9_SetRenderState(dev, D3DRS_SRGBWRITEENABLE, 0); check("sRGB when writing", 50, 50, 0xbcbcbc, 3);
    /* a clip plane: only what is right of the middle stays */
    D3DMATRIX mi = { .m = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } } }; IDirect3DDevice9_SetTransform(dev, D3DTS_WORLD, &mi); IDirect3DDevice9_SetTransform(dev, D3DTS_VIEW, &mi); IDirect3DDevice9_SetTransform(dev, D3DTS_PROJECTION, &mi); float pl[4] = { 1, 0, 0, 0 };
    clear(0xff000000); IDirect3DDevice9_SetClipPlane(dev, 0, pl); IDirect3DDevice9_SetRenderState(dev, D3DRS_CLIPPLANEENABLE, 1); for (int i = 0; i < 4; i++) q[i].z = .5f; IDirect3DDevice9_SetFVF(dev, FVF_L); IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, q, sizeof *q); IDirect3DDevice9_SetRenderState(dev, D3DRS_CLIPPLANEENABLE, 0); check("clip plane, away", 100, 100, 0, 1); check("clip plane, there", 500, 100, 0xffffff, 1);
    IDirect3DDevice9_SetRenderState(dev, D3DRS_FILLMODE, D3DFILL_WIREFRAME); clear(0xff000000); IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, q, sizeof *q); IDirect3DDevice9_SetRenderState(dev, D3DRS_FILLMODE, D3DFILL_SOLID); { DWORD c = px(200, 100); printf("info  lines only: %06lx (000000 is right, ffffff is filled)\n", c); }
    /* pictures with several samples per dot, copied to the screen */
    IDirect3DSurface9 *ms, *mz; if (SUCCEEDED(IDirect3D9_CheckDeviceMultiSampleType(d, 0, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, 1, D3DMULTISAMPLE_4_SAMPLES, 0)) && SUCCEEDED(IDirect3DDevice9_CreateRenderTarget(dev, 640, 480, D3DFMT_X8R8G8B8, D3DMULTISAMPLE_4_SAMPLES, 0, 0, &ms, 0)) && SUCCEEDED(IDirect3DDevice9_CreateDepthStencilSurface(dev, 640, 480, D3DFMT_D24S8, D3DMULTISAMPLE_4_SAMPLES, 0, 0, &mz, 0))) { IDirect3DSurface9 *oz; IDirect3DDevice9_GetDepthStencilSurface(dev, &oz); IDirect3DDevice9_SetRenderTarget(dev, 0, ms); IDirect3DDevice9_SetDepthStencilSurface(dev, mz); clear(0xff112233); quad(0, 0, 320, 480, .5f, 0xff8040c0); IDirect3DDevice9_SetRenderTarget(dev, 0, bb); IDirect3DDevice9_SetDepthStencilSurface(dev, oz); clear(0xff000000); IDirect3DDevice9_StretchRect(dev, ms, 0, bb, 0, D3DTEXF_NONE); check("4 samples, left", 100, 100, 0x8040c0, 1); check("4 samples, right", 500, 100, 0x112233, 1); } else printf("no    4 samples per dot\n");
    /* the depth as a texture: shadows */
    IDirect3DTexture9 *dt = 0; if (SUCCEEDED(IDirect3D9_CheckDeviceFormat(d, 0, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_TEXTURE, D3DFMT_D24S8)) && SUCCEEDED(IDirect3DDevice9_CreateTexture(dev, 256, 256, 1, D3DUSAGE_DEPTHSTENCIL, D3DFMT_D24S8, D3DPOOL_DEFAULT, &dt, 0))) { IDirect3DSurface9 *oz, *ds, *cs; IDirect3DTexture9 *ct; IDirect3DDevice9_GetDepthStencilSurface(dev, &oz); IDirect3DTexture9_GetSurfaceLevel(dt, 0, &ds); IDirect3DDevice9_CreateTexture(dev, 256, 256, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &ct, 0); IDirect3DTexture9_GetSurfaceLevel(ct, 0, &cs);
        IDirect3DDevice9_SetRenderTarget(dev, 0, cs); IDirect3DDevice9_SetDepthStencilSurface(dev, ds); clear(0xffffffff); IDirect3DDevice9_SetRenderState(dev, D3DRS_ZENABLE, 1); quad(0, 0, 128, 256, .25f, 0xffffffff); IDirect3DDevice9_SetRenderState(dev, D3DRS_ZENABLE, 0); IDirect3DDevice9_SetRenderTarget(dev, 0, bb); IDirect3DDevice9_SetDepthStencilSurface(dev, oz); clear(0xff202020);
        struct { float x, y, z, w; float u, v, s; } c[4] = { { 0, 0, .5f, 1, 0, 0, .5f }, { 200, 0, .5f, 1, 1, 0, .5f }, { 0, 200, .5f, 1, 0, 1, .5f }, { 200, 200, .5f, 1, 1, 1, .5f } }; IDirect3DPixelShader9 *pd = shader("ps_2_0\ndcl t0.xyz\ndcl_2d s0\ntexld r0, t0, s0\nmov oC0, r0\n", 1); IDirect3DDevice9_SetPixelShader(dev, pd); IDirect3DDevice9_SetTexture(dev, 0, (void *)dt); IDirect3DDevice9_SetFVF(dev, D3DFVF_XYZRHW | D3DFVF_TEX1 | D3DFVF_TEXCOORDSIZE3(0)); IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, c, sizeof *c); IDirect3DDevice9_SetPixelShader(dev, 0); IDirect3DDevice9_SetTexture(dev, 0, 0); check("shadow by a depth texture, dark", 50, 100, 0, 1); check("shadow by a depth texture, light", 150, 100, 0xffffff, 1); state(); } else printf("no    depth texture\n");
}
/* flat shading: one corner gives the colour of the whole piece, the first one in Direct3D (the second of the fan's piece).  Old games put the
   right colour only there and leave the others white.  Lines and pieces of all kinds, with and without a texture */
static void flat(void)
{
    enum { R = 0xffff0000, G = 0xff00ff00, B = 0xff0000ff, W = 0xffffffff };
#define P(x, y, c) { (x) - .5f, (y) - .5f, .5f, 1, c, 0, 0 }
    IDirect3DDevice9_SetTexture(dev, 0, 0); IDirect3DDevice9_SetFVF(dev, FVF_V); IDirect3DDevice9_SetRenderState(dev, D3DRS_SHADEMODE, D3DSHADE_FLAT); clear(0xff000000);
    V list[6] = { P(0, 0, R), P(100, 0, W), P(0, 100, W), P(200, 0, G), P(300, 0, W), P(200, 100, W) }; IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLELIST, 2, list, sizeof(V)); check("flat, separate pieces, first", 25, 25, 0xff0000, 1); check("flat, separate pieces, second", 225, 25, 0x00ff00, 1);
    V strip[5] = { P(0, 100, R), P(0, 200, G), P(100, 100, B), P(100, 200, W), P(200, 100, W) }; IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 3, strip, sizeof(V)); check("flat, strip, first", 20, 125, 0xff0000, 1); check("flat, strip, second", 80, 175, 0x00ff00, 1); check("flat, strip, third", 125, 125, 0x0000ff, 1);
    V fan[5] = { P(300, 200, W), P(300, 100, R), P(400, 100, G), P(400, 200, B), P(400, 300, W) }; IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLEFAN, 3, fan, sizeof(V)); check("flat, fan, first", 325, 125, 0xff0000, 1); check("flat, fan, second", 380, 160, 0x00ff00, 1); check("flat, fan, third", 380, 230, 0x0000ff, 1);
    V lines[4] = { P(0, 300.5f, R), P(200, 300.5f, W), P(0, 310.5f, G), P(200, 310.5f, W) }; IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_LINELIST, 2, lines, sizeof(V)); check("flat, lines, first", 100, 300, 0xff0000, 1); check("flat, lines, second", 100, 310, 0x00ff00, 1);
    V path[3] = { P(0, 320.5f, R), P(100, 320.5f, G), P(200, 320.5f, W) }; IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_LINESTRIP, 2, path, sizeof(V)); check("flat, path of lines, first", 50, 320, 0xff0000, 1); check("flat, path of lines, second", 150, 320, 0x00ff00, 1);
    static const WORD ix[6] = { 2, 1, 0, 3, 1, 2 }, fx[5] = { 0, 1, 2, 3, 4 }; V quads[4] = { P(0, 400, W), P(100, 400, W), P(0, 450, R), P(100, 450, G) }; IDirect3DDevice9_DrawIndexedPrimitiveUP(dev, D3DPT_TRIANGLELIST, 0, 4, 2, ix, D3DFMT_INDEX16, quads, sizeof(V)); check("flat, with a list of corners, first", 20, 412, 0xff0000, 1); check("flat, with a list of corners, second", 80, 440, 0x00ff00, 1);
    for (int i = 0; i < 5; i++) fan[i].x += 200; IDirect3DDevice9_DrawIndexedPrimitiveUP(dev, D3DPT_TRIANGLEFAN, 0, 5, 3, fx, D3DFMT_INDEX16, fan, sizeof(V)); check("flat, fan with a list of corners, first", 525, 125, 0xff0000, 1); check("flat, fan with a list of corners, second", 580, 160, 0x00ff00, 1); check("flat, fan with a list of corners, third", 580, 230, 0x0000ff, 1);
    IDirect3DTexture9 *t = tex(D3DFMT_A8R8G8B8, 16, 16, 4, 0, D3DPOOL_MANAGED); IDirect3DDevice9_SetTexture(dev, 0, (void *)t); V tl[3] = { P(200, 400, 0xff800000), P(300, 400, W), P(200, 470, W) }; IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLELIST, 1, tl, sizeof(V)); check("flat, with a texture", 220, 420, 0x800000, 1); IDirect3DDevice9_SetTexture(dev, 0, 0); IDirect3DTexture9_Release(t);
    IDirect3DDevice9_SetRenderState(dev, D3DRS_SHADEMODE, D3DSHADE_GOURAUD); V sm[3] = { P(400, 400, R), P(500, 400, B), P(400, 470, B) }; IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLELIST, 1, sm, sizeof(V)); check("smooth again", 401, 401, 0xf80006, 9);
}
static LRESULT CALLBACK wp(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcA(h, m, w, l); }
/* many small buffers that are made, changed and dropped while others are drawn: each one draws one field of the picture in its own colour */
static void fields(void)
{
    enum { N = 24, ROUNDS = 40 }; static IDirect3DVertexBuffer9 *vb[N * N]; static IDirect3DIndexBuffer9 *ib[N * N]; static int first[N * N], start[N * N]; static DWORD want[N * N]; unsigned seed = 1; int wrong = 0, made = 0, changed = 0, none = 0;
#define RND(n) ((seed = seed * 1103515245 + 12345) / 65536 % (n))
    IDirect3DDevice9_SetTexture(dev, 0, 0); IDirect3DDevice9_SetFVF(dev, FVF_V); IDirect3DSurface9 *rt, *sys = 0; D3DSURFACE_DESC sd; IDirect3DDevice9_GetRenderTarget(dev, 0, &rt); IDirect3DSurface9_GetDesc(rt, &sd); IDirect3DDevice9_CreateOffscreenPlainSurface(dev, sd.Width, sd.Height, sd.Format, D3DPOOL_SYSTEMMEM, &sys, 0);
    for (int r = 0; r < ROUNDS && sys; r++) {
        clear(0xff000000);
        for (int i = 0; i < N * N; i++) {
            float x = i % N * 10 - .5f, y = i / N * 10 - .5f; int fresh = !vb[i] || RND(3) == 0; void *p; int whole = RND(2);
            if (fresh) {
                if (vb[i]) IDirect3DVertexBuffer9_Release(vb[i]); if (ib[i]) IDirect3DIndexBuffer9_Release(ib[i]); int n = 4 + RND(RND(20) ? 200 : 9000), m = 6 + RND(RND(20) ? 300 : 90000); D3DPOOL pool = RND(2) ? D3DPOOL_MANAGED : D3DPOOL_DEFAULT; vb[i] = 0; ib[i] = 0; first[i] = RND(n - 3); start[i] = RND(m - 5); made++;
                if (FAILED(IDirect3DDevice9_CreateVertexBuffer(dev, n * sizeof(V), D3DUSAGE_WRITEONLY, FVF_V, pool, &vb[i], 0)) || FAILED(IDirect3DDevice9_CreateIndexBuffer(dev, m * 2, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, pool, &ib[i], 0))) { none++; if (vb[i]) IDirect3DVertexBuffer9_Release(vb[i]); vb[i] = 0; ib[i] = 0; continue; }
                static const WORD ix[6] = { 0, 1, 2, 2, 1, 3 }; IDirect3DIndexBuffer9_Lock(ib[i], whole ? 0 : start[i] * 2, whole ? 0 : 12, &p, 0); if (whole) memset(p, 0, m * 2); memcpy((WORD *)p + (whole ? start[i] : 0), ix, 12); IDirect3DIndexBuffer9_Unlock(ib[i]);
            }
            if (fresh || RND(4) == 0) {
                changed += !fresh; want[i] = 0xff000000 | (RND(256) << 16) | (RND(256) << 8) | RND(256); V v[4] = { { x, y, .5f, 1, want[i] }, { x + 10, y, .5f, 1, want[i] }, { x, y + 10, .5f, 1, want[i] }, { x + 10, y + 10, .5f, 1, want[i] } };
                IDirect3DVertexBuffer9_Lock(vb[i], first[i] * sizeof(V), sizeof v, &p, 0); memcpy(p, v, sizeof v); IDirect3DVertexBuffer9_Unlock(vb[i]);
            }
            int by = RND(2); IDirect3DDevice9_SetStreamSource(dev, 0, vb[i], by ? first[i] * sizeof(V) : 0, sizeof(V)); IDirect3DDevice9_SetIndices(dev, ib[i]); IDirect3DDevice9_DrawIndexedPrimitive(dev, D3DPT_TRIANGLELIST, by ? 0 : first[i], 0, 4, start[i], 2);
        }
        D3DLOCKED_RECT l; if (FAILED(IDirect3DDevice9_GetRenderTargetData(dev, rt, sys)) || FAILED(IDirect3DSurface9_LockRect(sys, &l, 0, D3DLOCK_READONLY))) { wrong = -1; break; }
        for (int i = 0; i < N * N; i++) if (vb[i]) { DWORD c = *(DWORD *)((char *)l.pBits + (i / N * 10 + 5) * l.Pitch + (i % N * 10 + 5) * 4); if ((c ^ want[i]) & 0xffffff) { if (wrong++ < 3) printf("field %d in round %d: %06lx, should be %06lx\n", i, r, c & 0xffffff, want[i] & 0xffffff); } } IDirect3DSurface9_UnlockRect(sys);
    }
    IDirect3DDevice9_SetStreamSource(dev, 0, 0, 0, 0); IDirect3DDevice9_SetIndices(dev, 0); for (int i = 0; i < N * N; i++) { if (vb[i]) IDirect3DVertexBuffer9_Release(vb[i]); if (ib[i]) IDirect3DIndexBuffer9_Release(ib[i]); } if (sys) IDirect3DSurface9_Release(sys); IDirect3DSurface9_Release(rt);
    if (wrong || none) { bad++; printf("WRONG many small buffers: %d fields wrong, %d buffers not made\n", wrong, none); } else { ok++; printf("OK    many small buffers: %d made, %d changed\n", made * 2, changed); } fflush(stdout);
}
int main(int argc, char **argv)
{
    WNDCLASSA wc = { .lpfnWndProc = wp, .hInstance = GetModuleHandleA(0), .lpszClassName = "t" }; RegisterClassA(&wc); HWND w = CreateWindowA("t", "d3d9test", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 700, 540, 0, 0, wc.hInstance, 0);
    double t0 = now(); d = Direct3DCreate9(D3D_SDK_VERSION); if (!d) { printf("no    Direct3D 9\n"); return 1; }
    D3DADAPTER_IDENTIFIER9 id; D3DCAPS9 cp; IDirect3D9_GetAdapterIdentifier(d, 0, 0, &id); IDirect3D9_GetDeviceCaps(d, 0, D3DDEVTYPE_HAL, &cp);
    printf("card: %s, vertex shader %lx, pixel shader %lx, texture %lu, %lu simultaneous textures (%.1f s)\n", id.Description, cp.VertexShaderVersion & 0xffff, cp.PixelShaderVersion & 0xffff, cp.MaxTextureWidth, cp.MaxSimultaneousTextures, now() - t0); fflush(stdout);
    D3DPRESENT_PARAMETERS pp = { .BackBufferWidth = 640, .BackBufferHeight = 480, .BackBufferFormat = D3DFMT_X8R8G8B8, .BackBufferCount = 1, .SwapEffect = D3DSWAPEFFECT_DISCARD, .hDeviceWindow = w, .Windowed = 1, .EnableAutoDepthStencil = 1, .AutoDepthStencilFormat = D3DFMT_D24S8, .PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE };
    HRESULT hr = IDirect3D9_CreateDevice(d, 0, D3DDEVTYPE_HAL, w, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &dev); if (FAILED(hr)) { printf("WRONG CreateDevice 0x%lx\n", hr); return 1; }
    printf("device after %.1f s\n", now() - t0); fflush(stdout); state(); IDirect3DDevice9_BeginScene(dev);
    clear(0xff102030); check("clear", 5, 5, 0x102030, 1);
    for (unsigned i = 0; i < sizeof F / sizeof *F; i++) {
        char n[80]; hr = IDirect3D9_CheckDeviceFormat(d, 0, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, 0, D3DRTYPE_TEXTURE, F[i].f);
        if (FAILED(hr)) { printf("no    texture %s\n", F[i].n); fflush(stdout); continue; }
        if (F[i].n[0] == 'L' || !strcmp(F[i].n, "A8") || !strcmp(F[i].n, "A8L8") || strchr(F[i].n, 'V') || strchr(F[i].n, 'F') || strchr(F[i].n, 'I') || strchr(F[i].n, '1') == F[i].n + 1 || F[i].n[0] == 'P' || F[i].n[0] == 'Y') { printf("yes   texture %s\n", F[i].n); fflush(stdout); continue; }
        for (int pool = 0; pool < 2; pool++) {
            IDirect3DTexture9 *t = tex(F[i].f, 64, 64, F[i].bytes, F[i].block, D3DPOOL_MANAGED); if (!t) { bad++; printf("WRONG texture %s cannot be made\n", F[i].n); break; }
            if (pool) { IDirect3DTexture9 *u; IDirect3DTexture9_Release(t); t = tex(F[i].f, 64, 64, F[i].bytes, F[i].block, D3DPOOL_SYSTEMMEM); if (!t || FAILED(IDirect3DDevice9_CreateTexture(dev, 64, 64, 0, 0, F[i].f, D3DPOOL_DEFAULT, &u, 0)) || FAILED(IDirect3DDevice9_UpdateTexture(dev, (void *)t, (void *)u))) { bad++; printf("WRONG texture %s: UpdateTexture\n", F[i].n); break; } IDirect3DTexture9_Release(t); t = u; }
            clear(0xff202020); IDirect3DDevice9_SetTexture(dev, 0, (void *)t); quad(10, 10, 64, 64, .5f, 0xffffffff); quad(100, 10, 32, 32, .5f, 0xffffffff); quad(150, 10, 16, 16, .5f, 0xffffffff); quad(200, 10, 2, 2, .5f, 0xffffffff);
            sprintf(n, "texture %s%s, full size", F[i].n, pool ? " (copied)" : ""); check(n, 40, 40, 0xff0000, 9); sprintf(n, "texture %s, half size", F[i].n); check(n, 110, 20, 0x00ff00, 9); sprintf(n, "texture %s, a quarter", F[i].n); check(n, 155, 15, 0x0000ff, 9); sprintf(n, "texture %s, 2 x 2", F[i].n); check(n, 200, 10, 0x0000ff, 9);
            IDirect3DDevice9_SetTexture(dev, 0, 0); IDirect3DTexture9_Release(t); }
    }
    /* middle tones: is something converted that should not be? */
    { static const struct { D3DFORMAT f; const char *n; DWORD usage; } M[] = { { D3DFMT_A8R8G8B8, "A8R8G8B8", 0 }, { D3DFMT_X8R8G8B8, "X8R8G8B8", 0 }, { D3DFMT_DXT1, "DXT1", 0 }, { D3DFMT_DXT5, "DXT5", 0 } };
      for (unsigned i = 0; i < 4; i++) for (int conv = 0; conv < 2; conv++) { IDirect3DTexture9 *t; D3DLOCKED_RECT r; char n[80]; if (FAILED(IDirect3DDevice9_CreateTexture(dev, 16, 16, 1, 0, M[i].f, D3DPOOL_MANAGED, &t, 0))) continue; IDirect3DTexture9_LockRect(t, 0, &r, 0, 0);
        if (M[i].f == D3DFMT_DXT1 || M[i].f == D3DFMT_DXT5) { for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) { unsigned char *p = (unsigned char *)r.pBits + y * r.Pitch + x * (M[i].f == D3DFMT_DXT1 ? 8 : 16); if (M[i].f == D3DFMT_DXT5) { p[0] = 0xff; memset(p + 1, 0, 7); p += 8; } *(WORD *)p = 0x8408; *(WORD *)(p + 2) = 0; memset(p + 4, 0, 4); } } else for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) ((DWORD *)((char *)r.pBits + y * r.Pitch))[x] = 0xff848242;
        IDirect3DTexture9_UnlockRect(t, 0); clear(0xff000000); IDirect3DDevice9_SetTexture(dev, 0, (void *)t); IDirect3DDevice9_SetSamplerState(dev, 0, D3DSAMP_SRGBTEXTURE, conv); quad(0, 0, 64, 64, .5f, 0xffffffff); sprintf(n, "middle tones, %s%s", M[i].n, conv ? ", converted by the game's wish" : ""); check(n, 30, 30, M[i].f == D3DFMT_DXT1 || M[i].f == D3DFMT_DXT5 ? (conv ? 0x3a380d : 0x848242) : (conv ? 0x3a380e : 0x848242), 4); IDirect3DDevice9_SetSamplerState(dev, 0, D3DSAMP_SRGBTEXTURE, 0); IDirect3DDevice9_SetTexture(dev, 0, 0); IDirect3DTexture9_Release(t); } }
    clear(0xff0000ff); IDirect3DDevice9_SetTexture(dev, 0, 0); IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHABLENDENABLE, 1); IDirect3DDevice9_SetRenderState(dev, D3DRS_SRCBLEND, D3DBLEND_SRCALPHA); IDirect3DDevice9_SetRenderState(dev, D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    quad(0, 0, 100, 100, .5f, 0x80ff0000); check("half transparent", 50, 50, 0x80007f, 3); IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHABLENDENABLE, 0);
    IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHATESTENABLE, 1); IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHAREF, 0x80); IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL); clear(0xff101010); quad(0, 0, 100, 100, .5f, 0x40ff0000); quad(100, 0, 100, 100, .5f, 0xc0ff0000);
    check("alpha test, away", 50, 50, 0x101010, 1); check("alpha test, there", 150, 50, 0xff0000, 1); IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHATESTENABLE, 0);
    clear(0xff000000); IDirect3DDevice9_SetRenderState(dev, D3DRS_ZENABLE, 1); quad(0, 0, 100, 100, .3f, 0xff00ff00); quad(0, 0, 200, 100, .6f, 0xffff0000); check("depth, in front", 50, 50, 0x00ff00, 1); check("depth, behind", 150, 50, 0xff0000, 1); IDirect3DDevice9_SetRenderState(dev, D3DRS_ZENABLE, 0);
    clear(0xff000000); IDirect3DDevice9_SetRenderState(dev, D3DRS_STENCILENABLE, 1); IDirect3DDevice9_SetRenderState(dev, D3DRS_STENCILREF, 1); IDirect3DDevice9_SetRenderState(dev, D3DRS_STENCILFUNC, D3DCMP_ALWAYS); IDirect3DDevice9_SetRenderState(dev, D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE); quad(0, 0, 100, 100, .5f, 0xff0000ff);
    IDirect3DDevice9_SetRenderState(dev, D3DRS_STENCILFUNC, D3DCMP_EQUAL); quad(0, 0, 200, 200, .5f, 0xffffff00); check("stencil, inside", 50, 50, 0xffff00, 1); check("stencil, outside", 150, 150, 0, 1); IDirect3DDevice9_SetRenderState(dev, D3DRS_STENCILENABLE, 0);
    IDirect3DTexture9 *rt = 0; IDirect3DSurface9 *bb, *rs; IDirect3DDevice9_GetRenderTarget(dev, 0, &bb);
    if (SUCCEEDED(IDirect3DDevice9_CreateTexture(dev, 128, 128, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &rt, 0))) { IDirect3DTexture9_GetSurfaceLevel(rt, 0, &rs); IDirect3DDevice9_SetRenderTarget(dev, 0, rs); clear(0xff00ffff); quad(0, 0, 64, 64, .5f, 0xffff00ff); IDirect3DDevice9_SetRenderTarget(dev, 0, bb); clear(0xff000000); IDirect3DDevice9_SetTexture(dev, 0, (void *)rt); quad(0, 0, 256, 256, .5f, 0xffffffff); check("drawing into a texture, top left", 30, 30, 0xff00ff, 1); check("drawing into a texture, bottom right", 200, 200, 0x00ffff, 1); IDirect3DDevice9_SetTexture(dev, 0, 0);
        IDirect3DDevice9_SetRenderTarget(dev, 0, rs); clear(0xff000000); IDirect3DDevice9_SetRenderState(dev, D3DRS_ZENABLE, 1); quad(0, 0, 64, 128, .3f, 0xff00ff00); quad(0, 0, 128, 128, .6f, 0xffff0000); IDirect3DDevice9_SetRenderState(dev, D3DRS_ZENABLE, 0); IDirect3DDevice9_SetRenderTarget(dev, 0, bb); clear(0xff000000); IDirect3DDevice9_SetTexture(dev, 0, (void *)rt); quad(0, 0, 128, 128, .5f, 0xffffffff); check("small picture with the depth of the screen, in front", 30, 60, 0x00ff00, 1); check("small picture with the depth of the screen, behind", 100, 60, 0xff0000, 1); IDirect3DDevice9_SetTexture(dev, 0, 0);
        IDirect3DDevice9_SetRenderTarget(dev, 0, rs); clear(0xff00ffff); quad(0, 0, 64, 64, .5f, 0xffff00ff); IDirect3DDevice9_SetRenderTarget(dev, 0, bb);
        RECT r2 = { 0, 0, 64, 64 }, r3 = { 300, 0, 400, 100 }; clear(0xff000000); hr = IDirect3DDevice9_StretchRect(dev, rs, &r2, bb, &r3, D3DTEXF_LINEAR); check("StretchRect", 350, 50, 0xff00ff, 1); }
    /* light and fog of the old kind */
    D3DMATRIX mi = { .m = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } } }; IDirect3DDevice9_SetTransform(dev, D3DTS_WORLD, &mi); IDirect3DDevice9_SetTransform(dev, D3DTS_VIEW, &mi); IDirect3DDevice9_SetTransform(dev, D3DTS_PROJECTION, &mi);
    D3DLIGHT9 li = { .Type = D3DLIGHT_DIRECTIONAL, .Diffuse = { 1, .5f, 0, 1 }, .Direction = { 0, 0, 1 } }; D3DMATERIAL9 ma = { .Diffuse = { 1, 1, 1, 1 } }; IDirect3DDevice9_SetLight(dev, 0, &li); IDirect3DDevice9_LightEnable(dev, 0, 1); IDirect3DDevice9_SetMaterial(dev, &ma); IDirect3DDevice9_SetRenderState(dev, D3DRS_LIGHTING, 1); IDirect3DDevice9_SetRenderState(dev, D3DRS_AMBIENT, 0x000040); IDirect3DDevice9_SetRenderState(dev, D3DRS_DIFFUSEMATERIALSOURCE, D3DMCS_MATERIAL);
    ma.Ambient.b = 1; IDirect3DDevice9_SetMaterial(dev, &ma); L q[4] = { { -.5f, .5f, .5f, 0, 0, -1, 0xffffffff, 0, 0 }, { .5f, .5f, .5f, 0, 0, -1, 0xffffffff, 1, 0 }, { -.5f, -.5f, .5f, 0, 0, -1, 0xffffffff, 0, 1 }, { .5f, -.5f, .5f, 0, 0, -1, 0xffffffff, 1, 1 } };
    clear(0xff202020); IDirect3DDevice9_SetFVF(dev, FVF_L); IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, q, sizeof *q); check("light", 320, 240, 0xff8040, 3); IDirect3DDevice9_SetRenderState(dev, D3DRS_LIGHTING, 0);
    float fs = 0, fe = 1; IDirect3DDevice9_SetRenderState(dev, D3DRS_FOGENABLE, 1); IDirect3DDevice9_SetRenderState(dev, D3DRS_FOGCOLOR, 0xff0000ff); IDirect3DDevice9_SetRenderState(dev, D3DRS_FOGVERTEXMODE, D3DFOG_LINEAR); IDirect3DDevice9_SetRenderState(dev, D3DRS_FOGSTART, *(DWORD *)&fs); IDirect3DDevice9_SetRenderState(dev, D3DRS_FOGEND, *(DWORD *)&fe);
    clear(0xff202020); for (int i = 0; i < 4; i++) q[i].c = 0xffff0000; IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, q, sizeof *q); check("fog", 320, 240, 0x800080, 3); IDirect3DDevice9_SetRenderState(dev, D3DRS_FOGENABLE, 0);
    shaders(); more(); flat(); fields();
    /* textures with 6 sides, and with depth */
    IDirect3DCubeTexture9 *cu = 0; if (SUCCEEDED(IDirect3DDevice9_CreateCubeTexture(dev, 32, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &cu, 0))) { D3DLOCKED_RECT r; for (int f = 0; f < 6; f++) { IDirect3DCubeTexture9_LockRect(cu, f, 0, &r, 0, 0); for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) ((DWORD *)((char *)r.pBits + y * r.Pitch))[x] = f == 4 ? 0xff00ff00 : 0xffff0000; IDirect3DCubeTexture9_UnlockRect(cu, f, 0); }
        struct { float x, y, z, w; float u, v, s; } c[4] = { { 0, 0, .5f, 1, -.5f, .5f, 1 }, { 100, 0, .5f, 1, .5f, .5f, 1 }, { 0, 100, .5f, 1, -.5f, -.5f, 1 }, { 100, 100, .5f, 1, .5f, -.5f, 1 } }; clear(0xff000000); IDirect3DDevice9_SetTexture(dev, 0, (void *)cu); IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1); IDirect3DDevice9_SetFVF(dev, D3DFVF_XYZRHW | D3DFVF_TEX1 | D3DFVF_TEXCOORDSIZE3(0)); IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, c, sizeof *c); check("texture with 6 sides", 50, 50, 0x00ff00, 1); state(); }
    IDirect3DVolumeTexture9 *vo = 0; if (SUCCEEDED(IDirect3DDevice9_CreateVolumeTexture(dev, 16, 16, 4, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &vo, 0))) { D3DLOCKED_BOX b; IDirect3DVolumeTexture9_LockBox(vo, 0, &b, 0, 0); for (int z = 0; z < 4; z++) for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) ((DWORD *)((char *)b.pBits + z * b.SlicePitch + y * b.RowPitch))[x] = z == 2 ? 0xff0000ff : 0xffff0000; IDirect3DVolumeTexture9_UnlockBox(vo, 0);
        struct { float x, y, z, w; float u, v, s; } c[4] = { { 0, 0, .5f, 1, 0, 0, .625f }, { 100, 0, .5f, 1, 1, 0, .625f }, { 0, 100, .5f, 1, 0, 1, .625f }, { 100, 100, .5f, 1, 1, 1, .625f } }; clear(0xff000000); IDirect3DDevice9_SetTexture(dev, 0, (void *)vo); IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1); IDirect3DDevice9_SetFVF(dev, D3DFVF_XYZRHW | D3DFVF_TEX1 | D3DFVF_TEXCOORDSIZE3(0)); IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, c, sizeof *c); check("texture with depth", 50, 50, 0x0000ff, 1); state(); }
    /* speed: 300 small textured pieces, each with its own call, like an old game */
    IDirect3DTexture9 *t1 = tex(D3DFMT_DXT1, 256, 256, 8, 1, D3DPOOL_MANAGED); if (!t1) t1 = tex(D3DFMT_A8R8G8B8, 256, 256, 4, 0, D3DPOOL_MANAGED); IDirect3DDevice9_SetTexture(dev, 0, (void *)t1); IDirect3DVertexBuffer9 *vb; IDirect3DDevice9_CreateVertexBuffer(dev, 300 * 4 * sizeof(V), D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, FVF_V, D3DPOOL_DEFAULT, &vb, 0);
    double a = now(); int pics = 0; while (now() - a < 4) { V *v; clear(0xff000000); IDirect3DVertexBuffer9_Lock(vb, 0, 0, (void **)&v, D3DLOCK_DISCARD); for (int i = 0; i < 300; i++) for (int k = 0; k < 4; k++) { V o = { (i % 20) * 32 + (k & 1) * 30, (i / 20) * 32 + (k >> 1) * 30, .5f, 1, 0xffffffff, k & 1, k >> 1 }; v[i * 4 + k] = o; } IDirect3DVertexBuffer9_Unlock(vb); IDirect3DDevice9_SetFVF(dev, FVF_V); IDirect3DDevice9_SetStreamSource(dev, 0, vb, 0, sizeof(V));
        for (int i = 0; i < 300; i++) { IDirect3DDevice9_SetRenderState(dev, D3DRS_TEXTUREFACTOR, i); IDirect3DDevice9_DrawPrimitive(dev, D3DPT_TRIANGLESTRIP, i * 4, 2); } IDirect3DDevice9_EndScene(dev); IDirect3DDevice9_Present(dev, 0, 0, 0, 0); IDirect3DDevice9_BeginScene(dev); pics++; MSG ms; while (PeekMessageA(&ms, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&ms); }
    printf("speed: %.1f pictures/s with 300 pieces each\n", pics / (now() - a));
    printf("%s: %d right, %d wrong, %.1f s\n", bad ? "D3D9 TEST FAIL" : "D3D9 TEST PASS", ok, bad, now() - t0); fflush(stdout); return 0;
}
