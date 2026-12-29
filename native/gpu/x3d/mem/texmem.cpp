// texmem.exe : how much memory textures of Direct3D 11 take while they are filled, with and without waiting for the graphics card in between
#include <windows.h>
#include <psapi.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <stdio.h>
#include <vector>
static ID3D11Device *dev; static ID3D11DeviceContext *ctx; static ID3D11Query *q;
static int mb() { PROCESS_MEMORY_COUNTERS_EX c = {}; c.cb = sizeof c; K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&c, sizeof c); return (int)(c.PrivateUsage >> 20); }
static double ms() { LARGE_INTEGER f, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); return t.QuadPart * 1000.0 / f.QuadPart; }
static void finish() { ctx->End(q); ctx->Flush(); BOOL d = FALSE; while (ctx->GetData(q, &d, sizeof d, 0) != S_OK) Sleep(0); }
static void test(const char *name, DXGI_FORMAT f, unsigned size, unsigned total, unsigned wait_mb, bool levels, bool fresh)
{
    static std::vector<unsigned char> data(16 << 20, 0x5a); int start = mb(), most = 0; double t0 = ms(), waited = 0;
    unsigned block = f == DXGI_FORMAT_BC1_UNORM ? 8 : f == DXGI_FORMAT_BC3_UNORM ? 16 : 0; std::vector<ID3D11Texture2D *> tex; unsigned long long sum = 0, since = 0; unsigned nl = 1; while (levels && size >> nl) nl++;
    D3D11_TEXTURE2D_DESC d = { size, size, nl, 1, f, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0, 0 };
    auto bytes = [&](unsigned l) { unsigned s = size >> l; if (!s) s = 1; return block ? (s + 3) / 4 * ((s + 3) / 4) * block : s * s * 4; };
    unsigned one = 0; for (unsigned l = 0; l < nl; l++) one += bytes(l); unsigned n = total * 1048576ull / one;
    if (!fresh) { for (unsigned i = 0; i < n; i++) { ID3D11Texture2D *t = NULL; if (FAILED(dev->CreateTexture2D(&d, NULL, &t))) { printf("no texture %u\n", i); break; } tex.push_back(t); } }
    int made = mb(); double t1 = ms();
    for (unsigned i = 0; i < n; i++) {
        if (fresh) { ID3D11Texture2D *t = NULL; if (FAILED(dev->CreateTexture2D(&d, NULL, &t))) { printf("no texture %u\n", i); break; } tex.push_back(t); }
        for (unsigned l = 0; l < nl; l++) { unsigned s = size >> l; if (!s) s = 1; ctx->UpdateSubresource(tex[i], l, NULL, data.data(), block ? (s + 3) / 4 * block : s * 4, 0); }
        sum += one; since += one; if (wait_mb && since >= (unsigned long long)wait_mb << 20) { double w = ms(); finish(); waited += ms() - w; since = 0; }
        if (!(i & 7)) { int m = mb(); if (m > most) most = m; }
    }
    double t2 = ms(); int filled = mb(); if (filled > most) most = filled; finish(); int done = mb(); double t3 = ms();
    for (auto t : tex) t->Release(); ctx->ClearState(); ctx->Flush(); finish(); int gone = mb(); Sleep(300); int later = mb();
    IDXGIDevice3 *x = NULL; if (SUCCEEDED(dev->QueryInterface(__uuidof(IDXGIDevice3), (void **)&x))) { x->Trim(); x->Release(); } HEAP_OPTIMIZE_RESOURCES_INFORMATION h = { HEAP_OPTIMIZE_RESOURCES_CURRENT_VERSION, 0 }; HeapSetInformation(NULL, HeapOptimizeResources, &h, sizeof h); Sleep(100);
    printf("%-34s %4u x %4u, %5.1f MB: start %d, made +%d (%.0f ms), at the most +%d, filled +%d (%.0f ms, waited %.0f), finished +%d (%.0f ms), released +%d, 0.3 s later +%d, trimmed +%d\n", name, (unsigned)tex.size(), size, sum / 1048576.0, start, made - start, t1 - t0, most - start, filled - start, t2 - t1, waited, done - start, t3 - t2, gone - start, later - start, mb() - start);
    fflush(stdout);
}
int main()
{
    D3D_FEATURE_LEVEL l; HRESULT hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &dev, &l, &ctx); if (FAILED(hr)) hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_WARP, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &dev, &l, &ctx);
    printf("device 0x%lx, level %x\n", (unsigned long)hr, l); D3D11_QUERY_DESC d = { D3D11_QUERY_EVENT, 0 }; dev->CreateQuery(&d, &q); finish();
    for (int round = 0; round < 2; round++) {
        test("BC3, first all, then filled", DXGI_FORMAT_BC3_UNORM, 1024, 300, 0, true, false);
        test("BC3, one after the other", DXGI_FORMAT_BC3_UNORM, 1024, 300, 0, true, true);
        test("BC3, waiting after 32 MB", DXGI_FORMAT_BC3_UNORM, 1024, 300, 32, true, true);
        test("BC3, waiting after 8 MB", DXGI_FORMAT_BC3_UNORM, 1024, 300, 8, true, true);
        test("BC1, one after the other", DXGI_FORMAT_BC1_UNORM, 512, 100, 0, true, true);
        test("BC1, waiting after 8 MB", DXGI_FORMAT_BC1_UNORM, 512, 100, 8, true, true);
        test("RGBA, one after the other", DXGI_FORMAT_B8G8R8A8_UNORM, 512, 300, 0, true, true);
        test("RGBA, waiting after 8 MB", DXGI_FORMAT_B8G8R8A8_UNORM, 512, 300, 8, true, true);
    }
}
