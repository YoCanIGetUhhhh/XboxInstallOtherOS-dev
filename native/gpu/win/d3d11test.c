/* d3d11test.c : what a program gets that asks for Direct3D 11: which level, whether its shaders are taken, whether it draws right, how fast.
   x86_64-w64-mingw32-gcc -O2 -o d3d11test.exe d3d11test.c -ld3d11 -ldxgi -ldxguid -luuid -lgdi32 -luser32 */
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdio.h>
static const char hlsl[] = "cbuffer C : register(b0) { float4 k; float4 m; } Texture2D t : register(t0); SamplerState s : register(s0); struct V { float4 p : SV_Position; float2 u : TEXCOORD0; };\n"
    "V vs(float3 p : POSITION, float2 u : TEXCOORD0) { V o; o.p = float4(p * m.xyz, 1); o.u = u; return o; }\n"
    "float4 ps(V i) : SV_Target { return t.Sample(s, i.u) * k; }\n";
typedef HRESULT (WINAPI *Compile)(const void *, SIZE_T, const char *, const D3D_SHADER_MACRO *, ID3DInclude *, const char *, const char *, UINT, UINT, ID3DBlob **, ID3DBlob **);
static double now(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return c.QuadPart * 1000.0 / f.QuadPart; }
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) { return DefWindowProcA(w, m, a, b); }
static void pump(void) { MSG m; while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); } }
int main(int argc, char **argv)
{
    static const D3D_FEATURE_LEVEL one[] = { 0xb100, 0xb000, 0xa100, 0xa000, 0x9300 }; double secs = argc > 1 ? atof(argv[1]) : 5; int i, good = 0, bad = 0;
    ID3D11Device *dev = NULL; ID3D11DeviceContext *ctx = NULL; IDXGISwapChain *sc = NULL; D3D_FEATURE_LEVEL got = 0; HRESULT hr; HMODULE dc = LoadLibraryA("d3dcompiler_47.dll"); Compile comp = dc ? (Compile)GetProcAddress(dc, "D3DCompile") : NULL;
    setvbuf(stdout, NULL, _IONBF, 0); WNDCLASSA wc = { 0, proc, 0, 0, GetModuleHandleA(NULL), NULL, LoadCursorA(NULL, IDC_ARROW), NULL, NULL, "d11" }; RegisterClassA(&wc);
    RECT r = { 0, 0, 640, 480 }; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE); HWND w = CreateWindowA("d11", "Direct3D 11", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 60, r.right - r.left, r.bottom - r.top, NULL, NULL, wc.hInstance, NULL); pump();
    printf("compiler: %s\n", comp ? "yes" : "no");
    for (i = 0; i < 5; i++) { ID3D11Device *d = NULL; D3D_FEATURE_LEVEL g = 0; hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, one + i, 1, D3D11_SDK_VERSION, &d, &g, NULL); printf("only level %x: 0x%lx, got %x\n", one[i], (unsigned long)hr, g); if (d) ID3D11Device_Release(d); }
    DXGI_SWAP_CHAIN_DESC sd; ZeroMemory(&sd, sizeof sd); sd.BufferDesc.Width = 640; sd.BufferDesc.Height = 480; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 1; sd.OutputWindow = w; sd.Windowed = TRUE;
    hr = D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &sd, &sc, &dev, &got, &ctx);
    printf("any level: 0x%lx, got %x\n", (unsigned long)hr, got); if (FAILED(hr)) { printf("D3D11 TEST no device\nD3D11 END\n"); return 1; }
    { IDXGIDevice *xd = NULL; IDXGIAdapter *ad = NULL; DXGI_ADAPTER_DESC x; if (SUCCEEDED(ID3D11Device_QueryInterface(dev, &IID_IDXGIDevice, (void **)&xd)) && SUCCEEDED(IDXGIDevice_GetAdapter(xd, &ad)) && SUCCEEDED(IDXGIAdapter_GetDesc(ad, &x))) printf("card: %ls, %04x:%04x, %lu MB\n", x.Description, x.VendorId, x.DeviceId, (unsigned long)(x.DedicatedVideoMemory >> 20)); }
    static const char *const tv[] = { "vs_4_0", "vs_5_0", "vs_4_0_level_9_3" }, *const tp[] = { "ps_4_0", "ps_5_0", "ps_4_0_level_9_3" }; ID3D11VertexShader *vs = NULL; ID3D11PixelShader *ps = NULL; ID3D11InputLayout *il = NULL;
    static const D3D11_INPUT_ELEMENT_DESC el[] = { { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 }, { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 } };
    for (i = 0; i < 3 && comp; i++) {
        ID3DBlob *a = NULL, *b = NULL, *e = NULL; HRESULT h1 = comp(hlsl, sizeof hlsl - 1, NULL, NULL, NULL, "vs", tv[i], 0, 0, &a, &e), h2 = comp(hlsl, sizeof hlsl - 1, NULL, NULL, NULL, "ps", tp[i], 0, 0, &b, NULL), h3 = E_FAIL, h4 = E_FAIL, h5 = E_FAIL; ID3D11VertexShader *v = NULL; ID3D11PixelShader *p = NULL; ID3D11InputLayout *l = NULL;
        if (a) { h3 = ID3D11Device_CreateVertexShader(dev, ID3D10Blob_GetBufferPointer(a), ID3D10Blob_GetBufferSize(a), NULL, &v); h5 = ID3D11Device_CreateInputLayout(dev, el, 2, ID3D10Blob_GetBufferPointer(a), ID3D10Blob_GetBufferSize(a), &l); } if (b) h4 = ID3D11Device_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &p);
        printf("shaders %s: compiled 0x%lx 0x%lx, taken 0x%lx 0x%lx, layout 0x%lx\n", tv[i], (unsigned long)h1, (unsigned long)h2, (unsigned long)h3, (unsigned long)h4, (unsigned long)h5); if (v && p && l && !vs) { vs = v; ps = p; il = l; }
    }
    static const float quad[] = { -1, 1, 0, 0, 0, 1, 1, 0, 1, 0, -1, -1, 0, 0, 1, 1, -1, 0, 1, 1 }; static const unsigned tex[4] = { 0xff0000ff, 0xff00ff00, 0xffff0000, 0xffffffff };
    D3D11_BUFFER_DESC bd = { sizeof quad, D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER }; D3D11_SUBRESOURCE_DATA in = { quad }; ID3D11Buffer *vb = NULL, *cb = NULL; printf("vertex buffer 0x%lx\n", (unsigned long)ID3D11Device_CreateBuffer(dev, &bd, &in, &vb));
    D3D11_BUFFER_DESC cd = { 32, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE }; printf("constant buffer 0x%lx\n", (unsigned long)ID3D11Device_CreateBuffer(dev, &cd, NULL, &cb));
    D3D11_TEXTURE2D_DESC td = { 2, 2, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE }; D3D11_SUBRESOURCE_DATA ti = { tex, 8 }; ID3D11Texture2D *t = NULL, *bb = NULL, *st = NULL; ID3D11ShaderResourceView *sv = NULL; ID3D11SamplerState *sm = NULL; ID3D11RenderTargetView *rt = NULL;
    printf("texture 0x%lx\n", (unsigned long)ID3D11Device_CreateTexture2D(dev, &td, &ti, &t)); if (t) ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)t, NULL, &sv);
    D3D11_SAMPLER_DESC sm_ = { D3D11_FILTER_MIN_MAG_MIP_POINT, D3D11_TEXTURE_ADDRESS_CLAMP, D3D11_TEXTURE_ADDRESS_CLAMP, D3D11_TEXTURE_ADDRESS_CLAMP, 0, 1, D3D11_COMPARISON_NEVER, { 0 }, 0, D3D11_FLOAT32_MAX }; ID3D11Device_CreateSamplerState(dev, &sm_, &sm);
    hr = IDXGISwapChain_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void **)&bb); if (bb) hr = ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)bb, NULL, &rt); printf("target 0x%lx\n", (unsigned long)hr);
    if (vs && ps && il && vb && cb && sv && sm && rt) {
        UINT stride = 20, off = 0; D3D11_VIEWPORT vp = { 0, 0, 640, 480, 0, 1 }; D3D11_MAPPED_SUBRESOURCE m; float clear[4] = { 0.25f, 0.5f, 0.75f, 1 }; double t0 = now(), t1; int n = 0, k, draws = argc > 2 ? atoi(argv[2]) : 100;
        for (;; n++) {
            pump(); ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rt, NULL); ID3D11DeviceContext_ClearRenderTargetView(ctx, rt, clear); ID3D11DeviceContext_RSSetViewports(ctx, 1, &vp); ID3D11DeviceContext_IASetInputLayout(ctx, il); ID3D11DeviceContext_IASetVertexBuffers(ctx, 0, 1, &vb, &stride, &off); ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
            ID3D11DeviceContext_VSSetShader(ctx, vs, NULL, 0); ID3D11DeviceContext_PSSetShader(ctx, ps, NULL, 0); ID3D11DeviceContext_VSSetConstantBuffers(ctx, 0, 1, &cb); ID3D11DeviceContext_PSSetConstantBuffers(ctx, 0, 1, &cb); ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, &sv); ID3D11DeviceContext_PSSetSamplers(ctx, 0, 1, &sm);
            for (k = 0; k < (n ? draws : 1); k++) { float q = n ? 1 - k * 0.5f / draws : 0.5f; if (SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { float *f = m.pData; f[0] = f[1] = f[2] = f[3] = 1; f[4] = f[5] = f[6] = q; f[7] = 1; ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)cb, 0); } ID3D11DeviceContext_Draw(ctx, 4, 0); }
            if (!n) {
                D3D11_TEXTURE2D_DESC s; ID3D11Texture2D_GetDesc(bb, &s); s.Usage = D3D11_USAGE_STAGING; s.BindFlags = 0; s.MiscFlags = 0; s.CPUAccessFlags = D3D11_CPU_ACCESS_READ; hr = ID3D11Device_CreateTexture2D(dev, &s, NULL, &st); if (st) { ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)st, (ID3D11Resource *)bb); hr = ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)st, 0, D3D11_MAP_READ, 0, &m); }
                static const int px[5][2] = { { 10, 10 }, { 200, 160 }, { 440, 160 }, { 200, 320 }, { 440, 320 } }; static const unsigned want[5] = { 0xffbf8040, 0xff0000ff, 0xff00ff00, 0xffff0000, 0xffffffff };
                printf("read back 0x%lx:", (unsigned long)hr); if (SUCCEEDED(hr)) { for (i = 0; i < 5; i++) { unsigned v = ((unsigned *)((char *)m.pData + px[i][1] * m.RowPitch))[px[i][0]]; int ok = 1, j; for (j = 0; j < 32; j += 8) if (abs((int)(v >> j & 255) - (int)(want[i] >> j & 255)) > 2) ok = 0; printf(" %08x%s", v, ok ? "" : "(WRONG)"); if (ok) good++; else bad++; } ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)st, 0); } printf("\n"); t0 = now();
            }
            hr = IDXGISwapChain_Present(sc, 0, 0); t1 = now(); if (t1 - t0 > secs * 1000) break;
        }
        printf("present 0x%lx, %d pictures of %d draws in %.1f s: %.1f pictures/s\n", (unsigned long)hr, n, draws, (t1 - t0) / 1000, n * 1000.0 / (t1 - t0));
    } else { bad = 5; printf("nothing to draw with\n"); }
    printf("D3D11 TEST level %x, %d right, %d wrong\nD3D11 END\n", got, good, bad); return bad != 0;
}
