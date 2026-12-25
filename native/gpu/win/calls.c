/* calls.exe: how long the calls take that Windows games make all the time */
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
typedef LONG (WINAPI *DELAY)(BOOLEAN, LARGE_INTEGER *);
static double now(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart / f.QuadPart; }
#define T(name, n, code) do { for (int r = 0; r < 2; r++) { double a = now(); for (int i = 0; i < (n); i++) { code; } double b = now(); if (r) { printf("call %-34s %9.2f us\n", name, (b - a) * 1e6 / (n)); fflush(stdout); } } } while (0)
static HANDLE e1, e2; static DWORD WINAPI pong(void *p) { for (;;) { WaitForSingleObject(e1, INFINITE); SetEvent(e2); } return 0; }
static CRITICAL_SECTION cs;
int main(void)
{
    MSG m; POINT p; HANDLE ev = CreateEventA(0, 1, 1, 0); LARGE_INTEGER z = { .QuadPart = 0 }, q; DELAY delay = (DELAY)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtDelayExecution");
    HWND w = CreateWindowA("static", "calls", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 340, 280, 0, 0, 0, 0); while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m); InitializeCriticalSection(&cs); DWORD tls = TlsAlloc(); BYTE keys[256]; HDC dc = GetDC(w); char buf[64];
    printf("READY\n"); fflush(stdout); Sleep(3000);
    T("nothing", 200000, __asm__ volatile("")); T("QueryPerformanceCounter", 20000, QueryPerformanceCounter(&q)); T("GetTickCount", 20000, GetTickCount()); T("timeGetTime", 20000, timeGetTime()); T("TlsGetValue", 20000, TlsGetValue(tls));
    T("critical section", 20000, EnterCriticalSection(&cs); LeaveCriticalSection(&cs)); T("HeapAlloc + HeapFree", 20000, HeapFree(GetProcessHeap(), 0, HeapAlloc(GetProcessHeap(), 0, 100)));
    T("NtDelayExecution(0)", 5000, delay(0, &z)); T("Sleep(0)", 5000, Sleep(0)); T("SetEvent", 2000, SetEvent(ev)); T("wait for an event that is set", 2000, WaitForSingleObject(ev, 0));
    T("PeekMessage, nothing there", 2000, PeekMessageA(&m, 0, 0, 0, PM_REMOVE)); T("GetCursorPos", 2000, GetCursorPos(&p)); T("GetAsyncKeyState", 2000, GetAsyncKeyState(VK_SPACE)); T("GetKeyboardState", 2000, GetKeyboardState(keys)); T("GetForegroundWindow", 2000, GetForegroundWindow());
    T("ReleaseDC + GetDC", 1000, ReleaseDC(w, dc); dc = GetDC(w)); T("GetPixel", 200, GetPixel(dc, 1, 1)); T("wsprintf", 5000, wsprintfA(buf, "%d %s", i, "abc"));
    e1 = CreateEventA(0, 0, 0, 0); e2 = CreateEventA(0, 0, 0, 0); CreateThread(0, 0, pong, 0, 0, 0); T("another thread answers (events)", 1000, SetEvent(e1); WaitForSingleObject(e2, INFINITE));
    HANDLE f = CreateFileA("C:\\calls.tmp", GENERIC_READ | GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); DWORD n; static char k4[65536]; WriteFile(f, k4, 65536, &n, 0); T("ReadFile 4 KB", 2000, SetFilePointer(f, (i & 15) << 12, 0, 0); ReadFile(f, k4, 4096, &n, 0)); CloseHandle(f); DeleteFileA("C:\\calls.tmp");
    printf("END\n"); return 0;
}
