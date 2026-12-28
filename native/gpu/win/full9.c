/* full9.exe width height seconds [w [deaf]]: (deaf: at 0,0 and no messages are read, like Oblivion during its film) Direct3D 9 on the whole screen (w: in a window). Corners: red, green, blue, white, a moving yellow box, grey behind it.
   mingw: -DCOBJMACROS -ld3d9 -lgdi32 -luser32 */
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d9.h>
#include <stdio.h>
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) { if (m == WM_CLOSE) { PostQuitMessage(0); return 0; } return DefWindowProcA(w, m, a, b); }
int main(int argc, char **argv)
{
    int W = argc > 1 ? atoi(argv[1]) : 640, H = argc > 2 ? atoi(argv[2]) : 480, win = argc > 4, deaf = argc > 5; double secs = argc > 3 ? atof(argv[3]) : 10; setvbuf(stdout, NULL, _IONBF, 0);
    WNDCLASSA c = { 0, proc, 0, 0, GetModuleHandleA(NULL), NULL, LoadCursorA(NULL, IDC_ARROW), NULL, NULL, "full9" }; RegisterClassA(&c); RECT r = { 0, 0, W, H }; if (win) AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    HWND w = CreateWindowA("full9", "Direct3D 9", win ? WS_OVERLAPPEDWINDOW | WS_VISIBLE : WS_POPUP | WS_VISIBLE, win && !deaf ? 200 : 0, win && !deaf ? 80 : 0, r.right - r.left, r.bottom - r.top, NULL, NULL, c.hInstance, NULL);
    IDirect3D9 *d = Direct3DCreate9(D3D_SDK_VERSION); D3DADAPTER_IDENTIFIER9 id; D3DDISPLAYMODE m; if (!d) { printf("no Direct3D 9\nFULL END\n"); return 1; } IDirect3D9_GetAdapterIdentifier(d, 0, 0, &id); IDirect3D9_GetAdapterDisplayMode(d, 0, &m);
    printf("card: %s; screen before: %ux%u, %d x %d\n", id.Description, m.Width, m.Height, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
    D3DPRESENT_PARAMETERS p; ZeroMemory(&p, sizeof p); p.BackBufferWidth = W; p.BackBufferHeight = H; p.BackBufferFormat = D3DFMT_X8R8G8B8; p.SwapEffect = D3DSWAPEFFECT_DISCARD; p.hDeviceWindow = w; p.Windowed = win; p.PresentationInterval = D3DPRESENT_INTERVAL_ONE; IDirect3DDevice9 *v = NULL;
    HRESULT hr = IDirect3D9_CreateDevice(d, 0, D3DDEVTYPE_HAL, w, D3DCREATE_HARDWARE_VERTEXPROCESSING, &p, &v); printf("device: 0x%lx, screen now: %d x %d\n", (unsigned long)hr, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)); if (!v) { printf("FULL END\n"); return 1; }
    GetClientRect(w, &r); POINT o = { 0, 0 }; ClientToScreen(w, &o); printf("window: %ld x %ld at %ld, %ld\n", r.right, r.bottom, o.x, o.y);
    LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a); int n = 0, end = 0; double t = 0;
    while (!end && t < secs) {
        MSG g; while (!deaf && PeekMessageA(&g, NULL, 0, 0, PM_REMOVE)) { if (g.message == WM_QUIT) end = 1; TranslateMessage(&g); DispatchMessageA(&g); }
        if (hr == D3DERR_DEVICELOST || hr == D3DERR_DEVICENOTRESET) {     /* as games do: wait until the screen is ours again, then Reset */
            static int lost; if (!lost++) printf("lost at %.1f s\n", t); hr = IDirect3DDevice9_TestCooperativeLevel(v); if (hr == D3DERR_DEVICENOTRESET) { hr = IDirect3DDevice9_Reset(v, &p); printf("reset: 0x%lx at %.1f s, screen %d x %d\n", (unsigned long)hr, t, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)); lost = 0; }
            if (hr) { Sleep(30); QueryPerformanceCounter(&b); t = (double)(b.QuadPart - a.QuadPart) / f.QuadPart; if (hr != D3DERR_DEVICELOST) hr = D3DERR_DEVICENOTRESET; continue; }
        }
        IDirect3DDevice9_Clear(v, 0, NULL, D3DCLEAR_TARGET, 0xff606060, 1, 0); int q = H / 6; D3DRECT x[4] = { { 0, 0, q, q }, { W - q, 0, W, q }, { 0, H - q, q, H }, { W - q, H - q, W, H } }; static const D3DCOLOR col[4] = { 0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffffff };
        for (int i = 0; i < 4; i++) IDirect3DDevice9_Clear(v, 1, &x[i], D3DCLEAR_TARGET, col[i], 1, 0); int at = (int)(t * W / 4) % (W - q); D3DRECT y = { at, H / 2 - q / 2, at + q, H / 2 + q / 2 }; IDirect3DDevice9_Clear(v, 1, &y, D3DCLEAR_TARGET, 0xffffff00, 1, 0);
        hr = IDirect3DDevice9_Present(v, NULL, NULL, NULL, NULL); n++; QueryPerformanceCounter(&b); t = (double)(b.QuadPart - a.QuadPart) / f.QuadPart;
    }
    printf("present: 0x%lx, %.1f pictures/s\n", (unsigned long)hr, n / t); IDirect3DDevice9_Release(v); printf("screen after: %d x %d\n", GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)); IDirect3D9_Release(d); printf("FULL END\n"); return 0;
}
