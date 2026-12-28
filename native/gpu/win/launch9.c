/* launch9.exe program args... : like the small start window of old games (it writes launch0.txt, the game launch.txt): looks at the card with Direct3D 9, shows a window for 4 seconds, starts the game and ends at once.
   mingw: -DCOBJMACROS -ld3d9 -lgdi32 -luser32 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d9.h>
#include <stdio.h>
int main(int argc, char **argv)
{
    char line[600] = ""; SECURITY_ATTRIBUTES inherit = { sizeof inherit, NULL, TRUE }; HANDLE f = CreateFileA("launch.txt", FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, CREATE_ALWAYS, 0, NULL); freopen("launch0.txt", "w", stdout); setvbuf(stdout, NULL, _IONBF, 0); for (int i = 1; i < argc; i++) { strcat(line, argv[i]); strcat(line, " "); }
    HWND w = CreateWindowA("static", "Launcher", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 300, 200, 420, 260, 0, 0, 0, 0); CreateWindowA("button", "Play", WS_CHILD | WS_VISIBLE, 150, 90, 100, 30, w, 0, 0, 0);
    IDirect3D9 *d = Direct3DCreate9(D3D_SDK_VERSION); if (d) {
        D3DADAPTER_IDENTIFIER9 id; D3DCAPS9 c; D3DDISPLAYMODE m; int n = IDirect3D9_GetAdapterModeCount(d, 0, D3DFMT_X8R8G8B8); IDirect3D9_GetAdapterIdentifier(d, 0, 0, &id); IDirect3D9_GetDeviceCaps(d, 0, D3DDEVTYPE_HAL, &c); IDirect3D9_GetAdapterDisplayMode(d, 0, &m);
        printf("launcher: %s, %d modes, programs %lx %lx, screen %ux%u\n", id.Description, n, (unsigned long)c.VertexShaderVersion, (unsigned long)c.PixelShaderVersion, m.Width, m.Height); IDirect3D9_Release(d);
    } else printf("launcher: no Direct3D 9\n");
    for (DWORD t = GetTickCount(); GetTickCount() - t < 4000; Sleep(20)) { MSG g; while (PeekMessageA(&g, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&g); DispatchMessageA(&g); } }
    STARTUPINFOA s = { sizeof s }; PROCESS_INFORMATION p; s.dwFlags = STARTF_USESTDHANDLES; s.hStdOutput = s.hStdError = f;
    BOOL ok = CreateProcessA(NULL, line, NULL, NULL, TRUE, 0, NULL, NULL, &s, &p); printf("launcher: started %s: %d, ends now\n", line, ok); DestroyWindow(w); return 0;
}
