/* d3d8test.c : does Direct3D 8 start, and with which card.  mingw: -DCOBJMACROS -lgdi32 -luser32 -luuid */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d8.h>
#include <stdio.h>
int main(void)
{
    HMODULE lib = LoadLibraryA("d3d8.dll"); IDirect3D8 *(WINAPI *make)(UINT) = lib ? (void *)GetProcAddress(lib, "Direct3DCreate8") : NULL; IDirect3D8 *d = make ? make(D3D_SDK_VERSION) : NULL; D3DADAPTER_IDENTIFIER8 a; D3DDISPLAYMODE m; D3DPRESENT_PARAMETERS p; IDirect3DDevice8 *v = NULL; HRESULT hr; setvbuf(stdout, NULL, _IONBF, 0);
    printf("Direct3D 8: %s\n", d ? "yes" : "no"); if (!d) { printf("D3D8 END\n"); return 1; }
    ZeroMemory(&a, sizeof a); IDirect3D8_GetAdapterIdentifier(d, 0, 0, &a); printf("card: %s, %s\n", a.Description, a.Driver); IDirect3D8_GetAdapterDisplayMode(d, 0, &m);
    HWND w = CreateWindowA("static", "Direct3D 8", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 60, 640, 480, NULL, NULL, NULL, NULL); ZeroMemory(&p, sizeof p); p.Windowed = TRUE; p.SwapEffect = D3DSWAPEFFECT_DISCARD; p.BackBufferFormat = m.Format; p.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
    hr = IDirect3D8_CreateDevice(d, 0, D3DDEVTYPE_HAL, w, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &p, &v); printf("device: 0x%lx\n", (unsigned long)hr);
    if (v) { IDirect3DSurface8 *b = NULL; D3DLOCKED_RECT r; hr = IDirect3DDevice8_Clear(v, 0, NULL, D3DCLEAR_TARGET, 0xff3366cc, 1, 0); IDirect3DDevice8_GetBackBuffer(v, 0, D3DBACKBUFFER_TYPE_MONO, &b); if (b && SUCCEEDED(IDirect3DSurface8_LockRect(b, &r, NULL, D3DLOCK_READONLY))) { printf("colour: %06lx (want 3366cc)\n", *(DWORD *)r.pBits & 0xffffff); IDirect3DSurface8_UnlockRect(b); } printf("present: 0x%lx\n", (unsigned long)IDirect3DDevice8_Present(v, NULL, NULL, NULL, NULL)); }
    printf("D3D8 END\n"); return 0;
}
