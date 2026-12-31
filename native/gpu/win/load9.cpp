// load9.exe seconds depth draws MB [plain] [layouts] [quit]: work like a big game of 2006. A tree of objects over much memory (moved and culled for each picture), and for the graphics card
// many textures, buffers and programs, of which a part is new every 5 s (another room). Says how fast it is, and how much of the CPU it needs.
// i686-w64-mingw32-g++ -O2 -march=pentium4 -mfpmath=387 -static -s -o load932.exe load9.cpp -ld3d9 -lgdi32 -luser32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <d3d9.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <vector>
static int memory_mb() { PROCESS_MEMORY_COUNTERS_EX c; ZeroMemory(&c, sizeof c); c.cb = sizeof c; return K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&c, sizeof c) ? (int)(c.PrivateUsage >> 20) : 0; }
static unsigned seed = 12345; static unsigned rnd() { seed = seed * 1103515245 + 12345; return seed >> 8; }
static float frnd(float a) { return (rnd() & 0xffff) / 65536.0f * a; }
struct Vec { float x, y, z; }; struct Mat { float m[3][3]; }; struct Xf { Mat r; Vec t; float s; };
static void mul(Mat *o, const Mat *a, const Mat *b) { for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) o->m[i][j] = a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j] + a->m[i][2] * b->m[2][j]; }
static __attribute__((noinline)) void combine(Xf *o, const Xf *p, const Xf *l)
{
    mul(&o->r, &p->r, &l->r); o->s = p->s * l->s; float x = l->t.x, y = l->t.y, z = l->t.z;
    o->t.x = p->t.x + p->s * (p->r.m[0][0] * x + p->r.m[0][1] * y + p->r.m[0][2] * z); o->t.y = p->t.y + p->s * (p->r.m[1][0] * x + p->r.m[1][1] * y + p->r.m[1][2] * z); o->t.z = p->t.z + p->s * (p->r.m[2][0] * x + p->r.m[2][1] * y + p->r.m[2][2] * z);
}
struct Obj; static std::vector<Obj *> seen;
struct Obj { Obj *parent = NULL; unsigned flags = 0, what = 0; Xf local, world; float br = 1; char pad[60]; virtual ~Obj() {} virtual void update(float t) = 0; virtual void cull(float d) = 0; };
struct Leaf : Obj {
    void update(float t) override { if (parent) combine(&world, &parent->world, &local); else world = local; if (flags & 16) local.t.x += t * 0.001f; }
    void cull(float d) override { float a = world.t.x * 0.6f + world.t.y * 0.8f - d; if (a > br || a < -br * 30) return; a = world.t.x * -0.8f + world.t.y * 0.6f - d; if (a > br || a < -br * 30) return; seen.push_back(this); }
};
struct Node : Obj {
    Obj **kids = NULL; unsigned n = 0, cap = 0;
    void add(Obj *o) { if (n == cap) { cap = cap ? cap * 2 : 4; kids = (Obj **)realloc(kids, cap * sizeof *kids); } kids[n++] = o; o->parent = this; }
    void update(float t) override { if (parent) combine(&world, &parent->world, &local); else world = local; for (unsigned i = 0; i < n; i++) kids[i]->update(t); }
    void cull(float d) override { if (flags & 2) return; float a = world.t.x * 0.6f - d; if (a > br * 1000) return; for (unsigned i = 0; i < n; i++) kids[i]->cull(d); }
};
static void *volatile sink; static int objects;
static Obj *make(int depth)
{
    Obj *o; if (!depth || rnd() % 7 == 0) o = new Leaf; else { Node *n = new Node; int k = 3 + rnd() % 5; for (int i = 0; i < k; i++) { Obj *c = make(depth - 1); n->add(c); sink = malloc(rnd() % 6000 + 40); } o = n; }
    objects++; memset(&o->local, 0, sizeof o->local); float a = frnd(6.28f); o->local.r.m[0][0] = cosf(a); o->local.r.m[0][1] = -sinf(a); o->local.r.m[1][0] = sinf(a); o->local.r.m[1][1] = cosf(a); o->local.r.m[2][2] = 1; o->local.s = 1; o->local.t.x = frnd(200) - 100; o->local.t.y = frnd(200) - 100; o->local.t.z = frnd(50); o->br = 1 + frnd(20); o->what = rnd(); if (rnd() % 10 == 0) o->flags |= 16; return o;
}
static IDirect3DDevice9 *v; static std::vector<IDirect3DTexture9 *> tex; static std::vector<IDirect3DVertexBuffer9 *> vb; static std::vector<IDirect3DIndexBuffer9 *> ib; static std::vector<IDirect3DPixelShader9 *> ps; static double texmb;
static bool plain;      /* textures without compression, in the memory of the graphics card only (the drawing by the processor on the test machines unpacks compressed ones once more) */
static IDirect3DTexture9 *picture(bool big)
{
    if (plain) {
        static IDirect3DTexture9 *from[2]; UINT s = big ? 1024 : 512; IDirect3DTexture9 *t = NULL, *&f = from[big]; if (!f) { v->CreateTexture(s, s, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &f, NULL); if (!f) return NULL; }
        for (UINT l = 0; l < f->GetLevelCount(); l++) { D3DLOCKED_RECT r; UINT w = s >> l; if (!w) w = 1; if (SUCCEEDED(f->LockRect(l, &r, NULL, 0))) { for (UINT y = 0; y < w; y += 8) ((unsigned *)((char *)r.pBits + y * r.Pitch))[rnd() % w] = rnd() * 2654435761u; f->UnlockRect(l); } }
        f->AddDirtyRect(NULL); if (FAILED(v->CreateTexture(s, s, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &t, NULL))) return NULL; v->UpdateTexture(f, t); texmb += s * s * 4 * 4 / 3 / 1048576.0; return t;
    }
    UINT s = big ? 1024 : 512; D3DFORMAT f = big ? D3DFMT_DXT5 : D3DFMT_DXT1; IDirect3DTexture9 *t = NULL; if (FAILED(v->CreateTexture(s, s, 0, 0, f, D3DPOOL_MANAGED, &t, NULL))) return NULL;
    for (UINT l = 0; l < t->GetLevelCount(); l++) { D3DLOCKED_RECT r; UINT w = (s >> l) + 3 >> 2; if (!w) w = 1; if (SUCCEEDED(t->LockRect(l, &r, NULL, 0))) { for (UINT y = 0; y < w; y++) { unsigned *p = (unsigned *)((char *)r.pBits + y * r.Pitch); for (UINT i = 0; i < w * (big ? 4 : 2); i++) p[i] = rnd() * 2654435761u; } t->UnlockRect(l); texmb += w * w * (big ? 16 : 8) / 1048576.0; } }
    return t;
}
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) { if (m == WM_CLOSE) { PostQuitMessage(0); return 0; } return DefWindowProcA(w, m, a, b); }
int main(int argc, char **argv)
{
    double secs = argc > 1 ? atof(argv[1]) : 20; int depth = argc > 2 ? atoi(argv[2]) : 8; unsigned draws = argc > 3 ? atoi(argv[3]) : 300; double mb = argc > 4 ? atof(argv[4]) : 200; bool quit = false, layouts = false, tiny = false; /* tiny: next to nothing to do for a graphics card made of software */ for (int i = 5; i < argc; i++) { if (!strcmp(argv[i], "layouts")) layouts = true; if (!strcmp(argv[i], "quit")) quit = true; if (!strcmp(argv[i], "plain")) plain = true; if (!strcmp(argv[i], "tiny")) tiny = true; } setvbuf(stdout, NULL, _IONBF, 0);
    WNDCLASSA c = { 0, proc, 0, 0, GetModuleHandleA(NULL), NULL, LoadCursorA(NULL, (LPCSTR)IDC_ARROW), NULL, NULL, "load9" }; RegisterClassA(&c); HWND w = CreateWindowA("load9", "Direct3D 9 load", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 200, 80, 500, 400, NULL, NULL, c.hInstance, NULL);
    IDirect3D9 *d = Direct3DCreate9(D3D_SDK_VERSION); if (!d) { printf("no Direct3D 9\nLOAD END\n"); return 1; }
    D3DPRESENT_PARAMETERS p; ZeroMemory(&p, sizeof p); p.BackBufferWidth = tiny ? 64 : 480; p.BackBufferHeight = tiny ? 48 : 360; p.BackBufferFormat = D3DFMT_X8R8G8B8; p.SwapEffect = D3DSWAPEFFECT_DISCARD; p.hDeviceWindow = w; p.Windowed = TRUE; p.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE; p.EnableAutoDepthStencil = TRUE; p.AutoDepthStencilFormat = D3DFMT_D24S8;
    HRESULT hr = d->CreateDevice(0, D3DDEVTYPE_HAL, w, D3DCREATE_HARDWARE_VERTEXPROCESSING, &p, &v); printf("device: 0x%lx\n", (unsigned long)hr); if (!v) { printf("LOAD END\n"); return 1; }
    Obj *root = make(depth); while (texmb < mb * 0.75) tex.push_back(picture(true)); while (texmb < mb) tex.push_back(picture(false));
    struct Corner { float x, y, z, u, v; }; const unsigned N = 121, T = 200;
    auto shape = [&]() { IDirect3DVertexBuffer9 *b = NULL; v->CreateVertexBuffer(N * sizeof(Corner), D3DUSAGE_WRITEONLY, D3DFVF_XYZ | D3DFVF_TEX1, D3DPOOL_MANAGED, &b, NULL); Corner *q; if (b && SUCCEEDED(b->Lock(0, 0, (void **)&q, 0))) { for (unsigned i = 0; i < N; i++) { q[i].x = i % 11 - 5.0f; q[i].y = i / 11 - 5.0f; q[i].z = frnd(1); q[i].u = i % 11 / 10.0f; q[i].v = i / 11 / 10.0f; } b->Unlock(); } vb.push_back(b);
        IDirect3DIndexBuffer9 *x = NULL; v->CreateIndexBuffer(T * 6, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED, &x, NULL); WORD *k; if (x && SUCCEEDED(x->Lock(0, 0, (void **)&k, 0))) { for (int i = 0; i < 100; i++) { WORD a = i / 10 * 11 + i % 10; WORD z[6] = { a, (WORD)(a + 1), (WORD)(a + 11), (WORD)(a + 1), (WORD)(a + 12), (WORD)(a + 11) }; memcpy(k + i * 6, z, 12); } x->Unlock(); } ib.push_back(x); };
    for (int i = 0; i < 600; i++) shape();
    /* layouts: like Oblivion, each shape has a vertex layout of its own, all with the same contents, and programs work on the corners, 20 of them */
    std::vector<IDirect3DVertexDeclaration9 *> dc; std::vector<IDirect3DVertexShader9 *> vs; static const D3DVERTEXELEMENT9 el[] = { { 0, 0, D3DDECLTYPE_FLOAT3, 0, D3DDECLUSAGE_POSITION, 0 }, { 0, 12, D3DDECLTYPE_FLOAT2, 0, D3DDECLUSAGE_TEXCOORD, 0 }, D3DDECL_END() };
    auto layout = [&](size_t i) { IDirect3DVertexDeclaration9 *x = NULL; v->CreateVertexDeclaration(el, &x); if (i < dc.size()) { dc[i]->Release(); dc[i] = x; } else dc.push_back(x); };
    if (layouts) { for (size_t i = 0; i < vb.size(); i++) layout(i); for (int i = 0; i < 20; i++) { float c5[4] = { 1, 1 - i * 0.01f, 1, 1 }; DWORD t[] = { 0xfffe0200, 0x05000051, 0xa00f0005, 0, 0, 0, 0, 0x0200001f, 0x80000000, 0x900f0000, 0x0200001f, 0x80000005, 0x900f0001, 0x03000014, 0xc00f0000, 0x90e40000, 0xa0e40000, 0x02000001, 0xe0030000, 0x90e40001, 0x02000001, 0xd00f0000, 0xa0e40005, 0xffff }; memcpy(t + 3, c5, 16); IDirect3DVertexShader9 *x = NULL; hr = v->CreateVertexShader(t, &x); if (x) vs.push_back(x); else printf("no vertex program: 0x%lx\n", (unsigned long)hr); } }
    for (int i = 0; i < 200; i++) { float c0[4] = { 0.5f + frnd(0.5f), 0.5f + frnd(0.5f), 0.5f + frnd(0.5f), 1 }; DWORD t[] = { 0xffff0200, 0x05000051, 0xa00f0000, 0, 0, 0, 0, 0x0200001f, 0x80000000, 0xb0030000, 0x0200001f, 0x90000000, 0xa00f0800, 0x03000042, 0x800f0000, 0xb0e40000, 0xa0e40800, 0x03000005, 0x800f0000, 0x80e40000, 0xa0e40000, 0x02000001, 0x800f0800, 0x80e40000, 0x0000ffff }; memcpy(t + 3, c0, 16); IDirect3DPixelShader9 *s = NULL; hr = v->CreatePixelShader(t, &s); if (!s) { printf("program: 0x%lx\n", (unsigned long)hr); break; } ps.push_back(s); }
    printf("%d objects, %u textures with %.0f MB, %u buffers, %u programs\n", objects, (unsigned)tex.size(), texmb, (unsigned)(vb.size() + ib.size()), (unsigned)ps.size());
    D3DMATRIX view = { { { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 600, 1 } } }, proj = { { { 1.8f, 0, 0, 0, 0, 2.4f, 0, 0, 0, 0, 1.001f, 1, 0, 0, -1, 0 } } }; v->SetTransform(D3DTS_VIEW, &view); v->SetTransform(D3DTS_PROJECTION, &proj); v->SetRenderState(D3DRS_LIGHTING, FALSE); v->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE); v->SetFVF(D3DFVF_XYZ | D3DFVF_TEX1); v->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
    LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a); double t = 0, last = 0, change = 5, cpu0 = 0, tick = 0, longest = 0; int n = 0, n0 = 0, end = 0; auto cpu = [] { FILETIME x, y, k, u; GetThreadTimes(GetCurrentThread(), &x, &y, &k, &u); return ((double)k.dwLowDateTime + u.dwLowDateTime + 4294967296.0 * ((double)k.dwHighDateTime + u.dwHighDateTime)) / 1e4; }; cpu0 = cpu();
    while (!end && t < secs) {
        MSG g; while (PeekMessageA(&g, NULL, 0, 0, PM_REMOVE)) { if (g.message == WM_QUIT) end = 1; TranslateMessage(&g); DispatchMessageA(&g); }
        seen.clear(); root->update(0.016f); root->cull(100 + n % 50); v->Clear(0, NULL, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xff304050, 1, 0); v->BeginScene(); unsigned step = seen.size() > draws ? seen.size() / draws : 1;
        D3DMATRIX vp; for (int r = 0; r < 4; r++) for (int s = 0; s < 4; s++) { vp.m[r][s] = 0; for (int j = 0; j < 4; j++) vp.m[r][s] += view.m[r][j] * proj.m[j][s]; }
        for (unsigned i = 0, k = 0; i < seen.size() && k < draws; i += step, k++) { Obj *o = seen[i]; const Xf &x = o->world; D3DMATRIX m; memset(&m, 0, sizeof m); for (int r = 0; r < 3; r++) for (int s = 0; s < 3; s++) m.m[r][s] = x.r.m[s][r]; m._41 = x.t.x * 0.5f; m._42 = x.t.y * 0.5f; m._43 = x.t.z; m._44 = 1; v->SetTransform(D3DTS_WORLD, &m); if (!tex.empty()) v->SetTexture(0, tex[(o->what + n / 30) % tex.size()]); if (!ps.empty()) v->SetPixelShader(ps[o->what / 7 % ps.size()]); unsigned q = o->what / 11 % vb.size(); if (layouts && !vs.empty()) { float c[4][4]; for (int r = 0; r < 4; r++) for (int s = 0; s < 4; s++) { c[s][r] = 0; for (int j = 0; j < 4; j++) c[s][r] += m.m[r][j] * vp.m[j][s]; } v->SetVertexShader(vs[o->what / 13 % vs.size()]); v->SetVertexShaderConstantF(0, c[0], 4); v->SetVertexDeclaration(dc[q]); } v->SetStreamSource(0, vb[q], 0, sizeof(Corner)); v->SetIndices(ib[q]); v->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, N, 0, T); }
        v->EndScene(); hr = v->Present(NULL, NULL, NULL, NULL); n++; QueryPerformanceCounter(&b); double now = (double)(b.QuadPart - a.QuadPart) / f.QuadPart; if (now - tick > longest) longest = now - tick; tick = t = now;
        if (t - last >= 5) { double k = cpu(); printf("%5.0f s: %5.1f pictures/s, %5.1f ms of a CPU for each, longest %4.0f ms, %u seen, %d MB, 0x%lx\n", t, (n - n0) / (t - last), (k - cpu0) / (n - n0), longest * 1000, (unsigned)seen.size(), memory_mb(), (unsigned long)hr); last = t; n0 = n; cpu0 = k; longest = 0; }
        if (t >= change && mb > 0) { change += 5; for (size_t i = rnd() % 4; i < tex.size(); i += 4) { D3DSURFACE_DESC e; bool big = false; if (tex[i]) { tex[i]->GetLevelDesc(0, &e); big = e.Width == 1024; tex[i]->Release(); } tex[i] = picture(big); } for (int i = 0; i < 100; i++) { if (vb[i]) vb[i]->Release(); if (ib[i]) ib[i]->Release(); } vb.erase(vb.begin(), vb.begin() + 100); ib.erase(ib.begin(), ib.begin() + 100); for (int i = 0; i < 100; i++) shape(); if (layouts) { for (int i = 0; i < 100; i++) dc[i]->Release(); dc.erase(dc.begin(), dc.begin() + 100); while (dc.size() < vb.size()) layout(dc.size()); } }
    }
    printf("all: %.1f pictures/s, 0x%lx\n", n / t, (unsigned long)hr); if (quit) { printf("LOAD END\n"); ExitProcess(0); }
    v->SetVertexDeclaration(NULL); v->SetVertexShader(NULL); for (auto x : dc) if (x) x->Release(); for (auto x : vs) x->Release(); for (auto x : tex) if (x) x->Release(); for (auto x : vb) if (x) x->Release(); for (auto x : ib) if (x) x->Release(); for (auto x : ps) x->Release(); printf("device: %lu left\n", v->Release()); d->Release(); printf("LOAD END\n"); return 0;
}
