/* mousegame.exe <seconds> <mode ...>: a full-screen program that wants the mouse the way old and new games do, and says what it gets.
 *   menu   the pointer of Windows, places from messages            own    no pointer of Windows, draws its own at the places from messages
 *   dinput DirectInput 5, the mouse belongs to the program         warp   how far the pointer is from the middle, then it is put back there
 *   di8    DirectInput 8 (Oblivion)
 *   raw    raw input (WM_INPUT)                                    clip   like own, and the pointer must not leave the window
 */
#define DIRECTINPUT_VERSION 0x0500
#define _WIN32_WINNT 0x0600
#include <windows.h>
#include <dinput.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
HRESULT WINAPI DirectInput8Create(HINSTANCE, DWORD, REFIID, LPVOID *, LPUNKNOWN); static const GUID IID_IDirectInput8A = { 0xBF798030, 0x483A, 0x4DA2, { 0xAA,0x99,0x5D,0x64,0xED,0x36,0x97,0x00 } };
static HWND win; static int was8; static long bigx, bigy, jumps, dis; static int W, H, mode_raw, hide; static long rx, ry, moves, downs, ups; static POINT at; static int keep;
static double now(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart / f.QuadPart; }
static LRESULT CALLBACK wp(HWND h, UINT m, WPARAM a, LPARAM l)
{
    if (m == WM_MOUSEMOVE) { at.x = (short)LOWORD(l); at.y = (short)HIWORD(l); moves++; }
    if (m == WM_LBUTTONDOWN) downs++;
    if (m == WM_LBUTTONUP) ups++;
    if (m == WM_SETCURSOR && hide) { SetCursor(NULL); return TRUE; }
    if (m == WM_INPUT && mode_raw) { RAWINPUT r; UINT n = sizeof r; if (GetRawInputData((HRAWINPUT)l, RID_INPUT, &r, &n, sizeof(RAWINPUTHEADER)) != (UINT)-1 && r.header.dwType == RIM_TYPEMOUSE) { if (r.data.mouse.usFlags & 1) moves += 1000; else { rx += r.data.mouse.lLastX; ry += r.data.mouse.lLastY; } } }
    return DefWindowProcA(h, m, a, l);
}
static void draw(int x, int y, const char *what)
{
    HDC d = GetDC(win); RECT r = { 0, 0, W, H }; static HDC md; static HBITMAP b;
    if (!md) { md = CreateCompatibleDC(d); b = CreateCompatibleBitmap(d, W, H); SelectObject(md, b); }
    FillRect(md, &r, (HBRUSH)GetStockObject(DKGRAY_BRUSH)); SetBkMode(md, TRANSPARENT); SetTextColor(md, 0xffffff); TextOutA(md, 40, 40, what, strlen(what));
    if (hide) { RECT p = { x - 2, y - 14, x + 3, y + 15 }, q = { x - 14, y - 2, x + 15, y + 3 }; HBRUSH g = CreateSolidBrush(0x00ff00); FillRect(md, &p, g); FillRect(md, &q, g); DeleteObject(g); }
    BitBlt(d, 0, 0, W, H, md, 0, 0, SRCCOPY); ReleaseDC(win, d);
}
static void show(int on) { if (on) while (ShowCursor(TRUE) < 0) ; else while (ShowCursor(FALSE) >= 0) ; hide = !on; SetCursor(on ? LoadCursorA(NULL, (LPCSTR)IDC_ARROW) : NULL); }
int main(int argc, char **argv)
{
    WNDCLASSA c = { .lpfnWndProc = wp, .hInstance = GetModuleHandleA(0), .lpszClassName = "mousegame", .hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW) };
    double secs = argc > 1 ? atof(argv[1]) : 12, t00 = now(); MSG m; IDirectInputA *di = 0; IDirectInputDeviceA *mouse = 0;
    RegisterClassA(&c); W = GetSystemMetrics(SM_CXSCREEN); H = GetSystemMetrics(SM_CYSCREEN);
    win = CreateWindowExA(WS_EX_TOPMOST, "mousegame", "Mouse game", WS_POPUP | WS_VISIBLE, 0, 0, W, H, 0, 0, c.hInstance, 0); SetForegroundWindow(win); SetFocus(win);
    printf("screen %d x %d\n", W, H); fflush(stdout);
    for (int i = 2; i < argc; i++) {
        const char *k = argv[i]; int di8 = !strcmp(k, "di8"), dinput = di8 || !strcmp(k, "dinput"), warp = !strcmp(k, "warp"); mode_raw = !strcmp(k, "raw"); int clip = !strcmp(k, "clip");
        double t0 = now(), next = t0 + 1; double px = W / 2, py = H / 2; long gr = 0, gl = 0, gv = 0; int lastx = -1, minx = 1 << 30, maxx = -1, frames = 0; HRESULT hr = 0; char line[400]; int n = 0; line[0] = 0; moves = 0; rx = ry = 0; downs = ups = 0; bigx = bigy = jumps = dis = 0;
        show(!strcmp(k, "menu")); RECT full = { 0, 0, W, H }; ClipCursor(clip ? &full : NULL);
        if (warp) SetCursorPos(W / 2, H / 2);
        if (mode_raw) { RAWINPUTDEVICE r = { 1, 2, 0, win }; RegisterRawInputDevices(&r, 1, sizeof r); }
        if (dinput) { if (di8 != was8 && di) { mouse->lpVtbl->Release(mouse); di->lpVtbl->Release(di); mouse = 0; di = 0; } was8 = di8; /* the same calls in both, only the version differs */
            if (!di) hr = di8 ? DirectInput8Create(c.hInstance, 0x0800, &IID_IDirectInput8A, (void **)&di, NULL) : DirectInputCreateA(c.hInstance, 0x0500, &di, NULL); if (di && !mouse) { hr = di->lpVtbl->CreateDevice(di, &GUID_SysMouse, &mouse, NULL); if (mouse) { mouse->lpVtbl->SetDataFormat(mouse, &c_dfDIMouse); hr = mouse->lpVtbl->SetCooperativeLevel(mouse, win, DISCL_EXCLUSIVE | DISCL_FOREGROUND); } } if (mouse) hr = mouse->lpVtbl->Acquire(mouse); }
        while (now() - t0 < secs) {
            long dx = 0, dy = 0;
            while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
            if (dinput && mouse) { DIMOUSESTATE s = { 0 }; HRESULT h2 = mouse->lpVtbl->GetDeviceState(mouse, sizeof s, &s); if (FAILED(h2)) mouse->lpVtbl->Acquire(mouse); else { static int was; dx = s.lX; dy = s.lY; if (!!(s.rgbButtons[0] & 128) != was) { was = !was; dis += was; } } }
            else if (warp) { POINT p; GetCursorPos(&p); dx = p.x - W / 2; dy = p.y - H / 2; if (dx || dy) SetCursorPos(W / 2, H / 2); }
            else if (mode_raw) { dx = rx; dy = ry; rx = ry = 0; }
            else { static int lasty; if (lastx >= 0) { dx = at.x - lastx; dy = at.y - lasty; } lastx = at.x; lasty = at.y; px = at.x; py = at.y; }
            if (dinput || warp || mode_raw) { px += dx; py += dy; if (px < 0) px = 0; if (px >= W) px = W - 1; if (py < 0) py = 0; if (py >= H) py = H - 1; }
            if (dx > 0) gr += dx; else gl -= dx; if (dy) gv += labs(dy); if (labs(dx) > labs(bigx)) bigx = dx; if (labs(dy) > labs(bigy)) bigy = dy; if (labs(dx) > 200 || labs(dy) > 200) jumps++;
            if (px < minx) minx = (int)px; if (px > maxx) maxx = (int)px; frames++;
            char t[200]; snprintf(t, sizeof t, "%s  right %ld  left %ld  up/down %ld  own pointer %d,%d", k, gr, gl, gv, (int)px, (int)py); draw((int)px, (int)py, t); Sleep(10);
            if (now() > next) { n += snprintf(line + n, sizeof line - n, " %+ld/%ld", gr, gl); next += 2; }
        }
        POINT p; GetCursorPos(&p);
        printf("MOUSE %-6s right %5ld left %5ld up/down %4ld  own pointer between %d and %d, at the end %d,%d; system pointer %ld,%ld; longest step %ld,%ld, jumps %ld; moves %ld, clicks %ld/%ld (DirectInput %ld), pictures/s %.0f%s;%s\n", k, gr, gl, gv, minx, maxx, (int)px, (int)py, p.x, p.y, bigx, bigy, jumps, moves, downs, ups, dis, frames / secs, FAILED(hr) ? ", FAILED" : "", line); fflush(stdout);
        if (mouse) mouse->lpVtbl->Unacquire(mouse); ClipCursor(NULL);
    }
    show(1); printf("MOUSE END after %.0f s\n", now() - t00); fflush(stdout); (void)keep; return 0;
}
