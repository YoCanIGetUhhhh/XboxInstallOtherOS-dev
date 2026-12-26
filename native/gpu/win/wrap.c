/* wrap.exe [seconds]: draws like a program that puts an old DirectDraw game (640 x 480, 256 colours, everything new in each picture) on
   the screen with Direct3D 9 or 11.  What does each way cost for a picture? */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <d3d9.h>
#include <d3d11.h>
#include <dxgi.h>
#include <d3dcompiler.h>
#include <stdio.h>
#define GW 640
#define GH 480
static double now(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart / f.QuadPart; }
static LRESULT CALLBACK wp(HWND h, UINT m, WPARAM a, LPARAM l) { return DefWindowProcA(h, m, a, l); }
static void pump(void) { MSG m; while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m); }
static BYTE game[GW * GH]; static DWORD pal[256]; static int W = 1280, H = 720; static double secs = 4;
static void play(int n) { for (int y = 0; y < GH; y += 1) memset(game + y * GW, (y + n) >> 2, GW); for (int y = 100; y < 164; y++) memset(game + y * GW + (n * 7) % 500, 255, 64); }
static void colours(void *to, int pitch) { for (int y = 0; y < GH; y++) { DWORD *d = (DWORD *)((char *)to + y * pitch); BYTE *s = game + y * GW; for (int x = 0; x < GW; x++) d[x] = pal[s[x]]; } }
typedef struct { float x, y, z, w; float u, v; } V9;
#define F9 (D3DFVF_XYZRHW | D3DFVF_TEX1)

static void nine(HWND w)
{
    static const char *name[] = { "dynamic texture", "managed texture", "texture in memory", "surface and StretchRect", "dynamic, picture read back", "dynamic, waits for the screen", "back buffer locked" };
    IDirect3D9 *d = Direct3DCreate9(D3D_SDK_VERSION); IDirect3DDevice9 *dev; HRESULT hr; if (!d) { printf("D3D9: none\n"); return; }
    D3DADAPTER_IDENTIFIER9 id; IDirect3D9_GetAdapterIdentifier(d, 0, 0, &id); printf("D3D9: %s, %s\n", id.Description, id.Driver);
    for (int m = 0; m < 7; m++) {
        D3DPRESENT_PARAMETERS p = { .BackBufferWidth = W, .BackBufferHeight = H, .BackBufferFormat = D3DFMT_X8R8G8B8, .BackBufferCount = 1, .SwapEffect = m == 6 ? D3DSWAPEFFECT_COPY : D3DSWAPEFFECT_DISCARD, .hDeviceWindow = w, .Windowed = 1, .Flags = m == 6 ? D3DPRESENTFLAG_LOCKABLE_BACKBUFFER : 0, .PresentationInterval = m == 5 ? D3DPRESENT_INTERVAL_ONE : D3DPRESENT_INTERVAL_IMMEDIATE };
        hr = IDirect3D9_CreateDevice(d, 0, D3DDEVTYPE_HAL, w, D3DCREATE_HARDWARE_VERTEXPROCESSING, &p, &dev); if (FAILED(hr)) { printf("D3D9: no device 0x%lx\n", hr); return; }
        IDirect3DTexture9 *t = 0, *s = 0; IDirect3DSurface9 *a = 0, *b = 0, *bb = 0, *r = 0; D3DLOCKED_RECT l;
        if (m == 1) hr = IDirect3DDevice9_CreateTexture(dev, GW, GH, 1, 0, D3DFMT_X8R8G8B8, D3DPOOL_MANAGED, &t, 0);
        else hr = IDirect3DDevice9_CreateTexture(dev, GW, GH, 1, m == 2 || m == 3 ? 0 : D3DUSAGE_DYNAMIC, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, &t, 0);
        if (m == 2) IDirect3DDevice9_CreateTexture(dev, GW, GH, 1, 0, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &s, 0);
        if (m == 3) { IDirect3DDevice9_CreateOffscreenPlainSurface(dev, GW, GH, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &a, 0); IDirect3DDevice9_CreateOffscreenPlainSurface(dev, GW, GH, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, &b, 0); }
        IDirect3DDevice9_GetBackBuffer(dev, 0, 0, D3DBACKBUFFER_TYPE_MONO, &bb); if (m == 4) IDirect3DDevice9_CreateOffscreenPlainSurface(dev, W, H, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &r, 0);
        IDirect3DDevice9_SetSamplerState(dev, 0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR); IDirect3DDevice9_SetSamplerState(dev, 0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); IDirect3DDevice9_SetRenderState(dev, D3DRS_LIGHTING, 0); IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        double t0 = now(), up = 0, dr = 0, pr = 0, rb = 0; int n = 0, bad = 0;
        while (now() - t0 < secs) {
            double x0 = now(); play(n);
            if (m == 3) { bad += FAILED(IDirect3DSurface9_LockRect(a, &l, 0, 0)); colours(l.pBits, l.Pitch); IDirect3DSurface9_UnlockRect(a); IDirect3DDevice9_UpdateSurface(dev, a, 0, b, 0); }
            else if (m == 6) { RECT q = { 0, 0, GW, GH }; bad += FAILED(IDirect3DSurface9_LockRect(bb, &l, &q, 0)); if (l.pBits) colours(l.pBits, l.Pitch); IDirect3DSurface9_UnlockRect(bb); }
            else { IDirect3DTexture9 *to = s ? s : t; bad += FAILED(IDirect3DTexture9_LockRect(to, 0, &l, 0, m == 1 || m == 2 ? 0 : D3DLOCK_DISCARD)); colours(l.pBits, l.Pitch); IDirect3DTexture9_UnlockRect(to, 0); if (s) { IDirect3DTexture9_AddDirtyRect(s, 0); IDirect3DDevice9_UpdateTexture(dev, (IDirect3DBaseTexture9 *)s, (IDirect3DBaseTexture9 *)t); } }
            double x1 = now();
            if (m != 6) IDirect3DDevice9_Clear(dev, 0, 0, D3DCLEAR_TARGET, 0, 1, 0);
            if (m == 3) { RECT q = { 160, 0, 1120, 720 }; bad += FAILED(IDirect3DDevice9_StretchRect(dev, b, 0, bb, &q, D3DTEXF_LINEAR)); }
            else if (m != 6) { V9 v[4] = { { 159.5f, -.5f, 0, 1, 0, 0 }, { 1119.5f, -.5f, 0, 1, 1, 0 }, { 159.5f, 719.5f, 0, 1, 0, 1 }, { 1119.5f, 719.5f, 0, 1, 1, 1 } }; IDirect3DDevice9_BeginScene(dev); IDirect3DDevice9_SetFVF(dev, F9); IDirect3DDevice9_SetTexture(dev, 0, (IDirect3DBaseTexture9 *)t); IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, v, sizeof(V9)); IDirect3DDevice9_EndScene(dev); }
            double x2 = now(); if (r) { bad += FAILED(IDirect3DDevice9_GetRenderTargetData(dev, bb, r)); IDirect3DSurface9_LockRect(r, &l, 0, D3DLOCK_READONLY); IDirect3DSurface9_UnlockRect(r); }
            double x3 = now(); IDirect3DDevice9_Present(dev, 0, 0, 0, 0); double x4 = now(); up += x1 - x0; dr += x2 - x1; rb += x3 - x2; pr += x4 - x3; n++; pump();
        }
        double s1 = now() - t0; printf("D3D9 %-32s %6.1f pictures/s; ms: new pixels %.2f, draw %.2f, read %.2f, show %.2f%s\n", name[m], n / s1, 1000 * up / n, 1000 * dr / n, 1000 * rb / n, 1000 * pr / n, bad ? ", ERRORS" : ""); fflush(stdout);
        if (r) IDirect3DSurface9_Release(r); if (a) IDirect3DSurface9_Release(a); if (b) IDirect3DSurface9_Release(b); if (bb) IDirect3DSurface9_Release(bb); if (s) IDirect3DTexture9_Release(s); if (t) IDirect3DTexture9_Release(t); IDirect3DDevice9_Release(dev);
    }
    IDirect3D9_Release(d);
}

static const char hlsl[] = "Texture2D t; SamplerState s; struct O { float4 p : SV_Position; float2 u : TEXCOORD0; };\n"
    "O vs(float4 p : POSITION) { O o; o.p = float4(p.xy, 0, 1); o.u = p.zw; return o; }\nfloat4 ps(O i) : SV_Target { return t.Sample(s, i.u); }\n";
static void eleven(HWND w)
{
    static const D3D_FEATURE_LEVEL all[] = { 0xb000, 0xa100, 0xa000, 0x9300, 0x9200, 0x9100 }; ID3D11Device *dev = 0; ID3D11DeviceContext *c = 0; D3D_FEATURE_LEVEL fl = 0; HRESULT hr;
    HRESULT (WINAPI *make)(void *, int, HMODULE, UINT, const D3D_FEATURE_LEVEL *, UINT, UINT, ID3D11Device **, D3D_FEATURE_LEVEL *, ID3D11DeviceContext **) = (void *)GetProcAddress(LoadLibraryA("d3d11.dll"), "D3D11CreateDevice");
    pD3DCompile comp = (pD3DCompile)GetProcAddress(LoadLibraryA("d3dcompiler_47.dll"), "D3DCompile"); if (!make || !comp) { printf("D3D11: no DLL\n"); return; }
    hr = make(0, D3D_DRIVER_TYPE_HARDWARE, 0, D3D11_CREATE_DEVICE_BGRA_SUPPORT, all, 3, D3D11_SDK_VERSION, &dev, &fl, &c); printf("D3D11 with level 10.0 or more: 0x%lx, level %x\n", hr, SUCCEEDED(hr) ? fl : 0);
    if (FAILED(hr)) { hr = make(0, D3D_DRIVER_TYPE_HARDWARE, 0, D3D11_CREATE_DEVICE_BGRA_SUPPORT, all, 6, D3D11_SDK_VERSION, &dev, &fl, &c); printf("D3D11 with any level: 0x%lx, level %x\n", hr, SUCCEEDED(hr) ? fl : 0); }
    if (FAILED(hr)) return;
    IDXGIDevice *xd; IDXGIAdapter *xa; IDXGIFactory *xf; IDXGISwapChain *sc; ID3D11Device_QueryInterface(dev, &IID_IDXGIDevice, (void **)&xd); IDXGIDevice_GetAdapter(xd, &xa); DXGI_ADAPTER_DESC ad; IDXGIAdapter_GetDesc(xa, &ad); printf("D3D11: %ls\n", ad.Description); IDXGIAdapter_GetParent(xa, &IID_IDXGIFactory, (void **)&xf);
    DXGI_SWAP_CHAIN_DESC sd = { .BufferDesc = { W, H, { 60, 1 }, DXGI_FORMAT_B8G8R8A8_UNORM }, .SampleDesc = { 1, 0 }, .BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT, .BufferCount = 1, .OutputWindow = w, .Windowed = 1 }; hr = IDXGIFactory_CreateSwapChain(xf, (IUnknown *)dev, &sd, &sc); if (FAILED(hr)) { printf("D3D11: no swap chain 0x%lx\n", hr); return; }
    ID3D11Texture2D *bb, *t[2], *st; ID3D11RenderTargetView *rv; ID3D11ShaderResourceView *sv[2]; IDXGISwapChain_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void **)&bb); hr = ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)bb, 0, &rv); if (FAILED(hr)) printf("view 0x%lx\n", hr);
    ID3DBlob *vb, *pb, *e = 0; int l9 = fl < 0xa000; hr = comp(hlsl, sizeof hlsl - 1, 0, 0, 0, "vs", l9 ? "vs_4_0_level_9_1" : "vs_4_0", 0, 0, &vb, &e); if (FAILED(hr)) { printf("vs 0x%lx %s\n", hr, e ? (char *)ID3D10Blob_GetBufferPointer(e) : ""); return; } hr = comp(hlsl, sizeof hlsl - 1, 0, 0, 0, "ps", l9 ? "ps_4_0_level_9_1" : "ps_4_0", 0, 0, &pb, &e); if (FAILED(hr)) { printf("ps 0x%lx\n", hr); return; }
    ID3D11VertexShader *vs; ID3D11PixelShader *ps; ID3D11InputLayout *il; ID3D11Buffer *b; ID3D11SamplerState *ss; hr = ID3D11Device_CreateVertexShader(dev, ID3D10Blob_GetBufferPointer(vb), ID3D10Blob_GetBufferSize(vb), 0, &vs); if (FAILED(hr)) printf("vertex shader 0x%lx\n", hr); hr = ID3D11Device_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(pb), ID3D10Blob_GetBufferSize(pb), 0, &ps); if (FAILED(hr)) printf("pixel shader 0x%lx\n", hr);
    D3D11_INPUT_ELEMENT_DESC ie = { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 }; ID3D11Device_CreateInputLayout(dev, &ie, 1, ID3D10Blob_GetBufferPointer(vb), ID3D10Blob_GetBufferSize(vb), &il);
    static const float q[16] = { -.75f, 1, 0, 0, .75f, 1, 1, 0, -.75f, -1, 0, 1, .75f, -1, 1, 1 }; D3D11_BUFFER_DESC bd = { sizeof q, D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER }; D3D11_SUBRESOURCE_DATA in = { q }; ID3D11Device_CreateBuffer(dev, &bd, &in, &b);
    D3D11_SAMPLER_DESC sm = { .Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR, .AddressU = D3D11_TEXTURE_ADDRESS_CLAMP, .AddressV = D3D11_TEXTURE_ADDRESS_CLAMP, .AddressW = D3D11_TEXTURE_ADDRESS_CLAMP, .MaxAnisotropy = 1, .ComparisonFunc = D3D11_COMPARISON_NEVER, .MaxLOD = D3D11_FLOAT32_MAX }; ID3D11Device_CreateSamplerState(dev, &sm, &ss);
    for (int i = 0; i < 2; i++) { D3D11_TEXTURE2D_DESC td = { GW, GH, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, i ? D3D11_USAGE_DEFAULT : D3D11_USAGE_DYNAMIC, D3D11_BIND_SHADER_RESOURCE, i ? 0 : D3D11_CPU_ACCESS_WRITE }; hr = ID3D11Device_CreateTexture2D(dev, &td, 0, &t[i]); if (FAILED(hr)) { printf("texture 0x%lx\n", hr); return; } ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)t[i], 0, &sv[i]); }
    D3D11_TEXTURE2D_DESC rd = { W, H, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ }; hr = ID3D11Device_CreateTexture2D(dev, &rd, 0, &st); if (FAILED(hr)) { printf("staging 0x%lx\n", hr); st = 0; }
    static const char *name[] = { "dynamic texture", "UpdateSubresource", "dynamic, picture read back", "dynamic, waits for the screen" }; static DWORD mem[GW * GH];
    for (int m = 0; m < 4; m++) { if (m == 2 && !st) continue;
        double t0 = now(), up = 0, dr = 0, rb = 0, pr = 0; int n = 0, bad = 0;
        while (now() - t0 < secs) {
            double x0 = now(); play(n); int k = m == 1; D3D11_MAPPED_SUBRESOURCE mp;
            if (k) { colours(mem, GW * 4); ID3D11DeviceContext_UpdateSubresource(c, (ID3D11Resource *)t[1], 0, 0, mem, GW * 4, 0); } else { hr = ID3D11DeviceContext_Map(c, (ID3D11Resource *)t[0], 0, D3D11_MAP_WRITE_DISCARD, 0, &mp); if (FAILED(hr)) bad++; else { colours(mp.pData, mp.RowPitch); ID3D11DeviceContext_Unmap(c, (ID3D11Resource *)t[0], 0); } }
            double x1 = now(); float black[4] = { 0, 0, 0, 1 }; UINT st4 = 16, o = 0; D3D11_VIEWPORT vp = { 0, 0, W, H, 0, 1 }; ID3D11DeviceContext_OMSetRenderTargets(c, 1, &rv, 0); ID3D11DeviceContext_ClearRenderTargetView(c, rv, black); ID3D11DeviceContext_RSSetViewports(c, 1, &vp); ID3D11DeviceContext_IASetInputLayout(c, il); ID3D11DeviceContext_IASetVertexBuffers(c, 0, 1, &b, &st4, &o); ID3D11DeviceContext_IASetPrimitiveTopology(c, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
            ID3D11DeviceContext_VSSetShader(c, vs, 0, 0); ID3D11DeviceContext_PSSetShader(c, ps, 0, 0); ID3D11DeviceContext_PSSetShaderResources(c, 0, 1, &sv[k]); ID3D11DeviceContext_PSSetSamplers(c, 0, 1, &ss); ID3D11DeviceContext_Draw(c, 4, 0);
            double x2 = now(); if (m == 2) { ID3D11DeviceContext_CopyResource(c, (ID3D11Resource *)st, (ID3D11Resource *)bb); hr = ID3D11DeviceContext_Map(c, (ID3D11Resource *)st, 0, D3D11_MAP_READ, 0, &mp); if (FAILED(hr)) bad++; else ID3D11DeviceContext_Unmap(c, (ID3D11Resource *)st, 0); }
            double x3 = now(); hr = IDXGISwapChain_Present(sc, m == 3, 0); bad += FAILED(hr); double x4 = now(); up += x1 - x0; dr += x2 - x1; rb += x3 - x2; pr += x4 - x3; n++; pump();
        }
        double s1 = now() - t0; printf("D3D11 %-31s %6.1f pictures/s; ms: new pixels %.2f, draw %.2f, read %.2f, show %.2f%s\n", name[m], n / s1, 1000 * up / n, 1000 * dr / n, 1000 * rb / n, 1000 * pr / n, bad ? ", ERRORS" : ""); fflush(stdout);
    }
}
static void gdi(HWND w)
{
    static DWORD mem[GW * GH]; HDC dc = GetDC(w); BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), GW, -GH, 1, 32 } };
    for (int m = 0; m < 2; m++) { SetStretchBltMode(dc, m ? HALFTONE : COLORONCOLOR); double t0 = now(); int n = 0; while (now() - t0 < secs) { play(n++); colours(mem, GW * 4); StretchDIBits(dc, 160, 0, 960, 720, 0, 0, GW, GH, mem, &bi, DIB_RGB_COLORS, SRCCOPY); GdiFlush(); pump(); }
        printf("GDI %-33s %6.1f pictures/s\n", m ? "stretched, smooth" : "stretched", n / (now() - t0)); fflush(stdout); }
    ReleaseDC(w, dc);
}
int main(int n, char **a)
{
    if (n > 1) secs = atof(a[1]);
    WNDCLASSA wc = { .lpfnWndProc = wp, .hInstance = GetModuleHandleA(0), .lpszClassName = "wrap" }; RegisterClassA(&wc); HWND w = CreateWindowA("wrap", "wrap", WS_POPUP | WS_VISIBLE, 0, 0, W, H, 0, 0, wc.hInstance, 0); pump();
    for (int i = 0; i < 256; i++) pal[i] = 0xff000000 | i << 16 | (255 - i) << 8 | (i * 7 & 255);
    double t0 = now(); int k = 0; while (now() - t0 < 1) { static DWORD mem[GW * GH]; play(k++); colours(mem, GW * 4); } printf("the game itself: %.2f ms for a picture\n", 1000 * (now() - t0) / k); fflush(stdout);
    if (n < 3 || strchr(a[2], '9')) nine(w); if (n < 3 || strchr(a[2], '1')) eleven(w); if (n < 3 || strchr(a[2], 'g')) gdi(w); printf("WRAP END\n"); fflush(stdout); return 0;
}
