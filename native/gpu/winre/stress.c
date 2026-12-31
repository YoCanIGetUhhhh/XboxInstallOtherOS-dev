/* stress.exe FOLDER [heavy|light|mix|crash] : work of all kinds for a small Windows in the engine, until it is stopped. A line every 10 s, also to COM1.
   light: most of the time the CPUs have nothing to do; mix: a minute of this, a minute of that; crash: a blue screen after 20 s.
   x86_64-w64-mingw32-gcc -O2 -msse2 -mcx16 -static -s -o stress.exe stress.c -lgdi32 -luser32 -lwinmm */
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static volatile LONG64 n[8]; static volatile LONG bad; static char dir[MAX_PATH]; static char what[300];
static void wrong(const char *s, long long a, long long b) { InterlockedIncrement(&bad); snprintf(what, sizeof what, "%s %lld %lld", s, a, b); }
static volatile LONG light;     /* now */
static void rest(int ms) { if (light) Sleep(ms); }
static unsigned rnd(unsigned *s) { *s ^= *s << 13; *s ^= *s >> 17; return *s ^= *s << 5; }

static DWORD WINAPI cpu(void *p)
{
    unsigned s = 1 + (unsigned)(size_t)p; size_t m = 16 << 20; unsigned *a = VirtualAlloc(0, m * 4, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    for (size_t i = 0; i < m; i++) a[i] = (unsigned)i * 2654435761u;
    for (;;) {
        double x = 1; unsigned h = 0;
        for (int i = 0; i < 200000; i++) { unsigned k = rnd(&s) & (m - 1); if (a[k] != k * 2654435761u) wrong("memory", k, a[k]); h += a[k]; x = x * 1.0000001 + (h & 1); }
        if (x < 0) wrong("sum", 0, 0);
        InterlockedIncrement64(&n[0]); rest(400);
    }
}
static HANDLE ev[2];
static DWORD WINAPI ping(void *p) { int i = (int)(size_t)p; for (;;) { WaitForSingleObject(ev[i], INFINITE); InterlockedIncrement64(&n[1]); if (light && !(n[1] & 63)) Sleep(3); SetEvent(ev[!i]); } }
typedef struct { SLIST_ENTRY e; volatile LONG used; } item;
static SLIST_HEADER *head; static CRITICAL_SECTION cs; static LONG inside;
static DWORD WINAPI slist(void *p)
{
    (void)p;
    for (;;) {
        for (int i = 0; i < 2000; i++) {
            item *a = (item *)InterlockedPopEntrySList(head), *b = (item *)InterlockedPopEntrySList(head);
            if (a) { if (InterlockedExchange(&a->used, 1)) wrong("slist", (LONG64)a, 0); }
            if (b) { if (InterlockedExchange(&b->used, 1)) wrong("slist", (LONG64)b, 0); InterlockedExchange(&b->used, 0); InterlockedPushEntrySList(head, &b->e); }
            if (a) { InterlockedExchange(&a->used, 0); InterlockedPushEntrySList(head, &a->e); }
            EnterCriticalSection(&cs); if (++inside != 1) wrong("section", inside, 0); inside--; LeaveCriticalSection(&cs);
        }
        InterlockedIncrement64(&n[2]); Sleep(1); rest(20);
    }
}
static DWORD WINAPI files(void *p)
{
    unsigned s = 77; char f[MAX_PATH]; unsigned *b = malloc(1 << 20), *c = malloc(1 << 20); (void)p;
    for (int k = 0;; k++) {
        snprintf(f, sizeof f, "%s\\t%d.bin", dir, k & 3); unsigned key = rnd(&s); DWORD got;
        HANDLE h = CreateFileA(f, GENERIC_READ | GENERIC_WRITE, 0, 0, CREATE_ALWAYS, k & 1 ? FILE_FLAG_NO_BUFFERING | FILE_FLAG_WRITE_THROUGH : 0, 0);
        if (h == INVALID_HANDLE_VALUE) { snprintf(what, sizeof what, "no file: %lu", GetLastError()); Sleep(5000); continue; }
        unsigned *B = VirtualAlloc(0, 1 << 20, MEM_COMMIT, PAGE_READWRITE), *C = VirtualAlloc(0, 1 << 20, MEM_COMMIT, PAGE_READWRITE);
        for (int i = 0; i < 24; i++) { for (int j = 0; j < 1 << 18; j++) B[j] = key + i * 1000003u + j; if (!WriteFile(h, B, 1 << 20, &got, 0) || got != 1 << 20) wrong("write", GetLastError(), i); }
        SetFilePointer(h, 0, 0, FILE_BEGIN);
        for (int i = 0; i < 24; i++) { if (!ReadFile(h, C, 1 << 20, &got, 0) || got != 1 << 20) wrong("read", GetLastError(), i); else for (int j = 0; j < 1 << 18; j++) if (C[j] != key + i * 1000003u + j) { wrong("file", i, j); break; } }
        VirtualFree(B, 0, MEM_RELEASE); VirtualFree(C, 0, MEM_RELEASE); CloseHandle(h); InterlockedAdd64(&n[3], 48); rest(1500);
    }
    free(b); free(c);
}
static DWORD WINAPI pages(void *p)
{
    (void)p;
    for (;;) {
        char *a = VirtualAlloc(0, 32 << 20, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!a) { Sleep(100); continue; }
        for (int i = 0; i < 32 << 20; i += 4096) a[i] = (char)i; DWORD old;
        VirtualProtect(a, 16 << 20, PAGE_READONLY, &old); for (int i = 0; i < 32 << 20; i += 4096) if (a[i]) wrong("page", i, a[i]);
        VirtualFree(a, 0, MEM_RELEASE); InterlockedIncrement64(&n[4]); Sleep(5); rest(200);
    }
}
static DWORD WINAPI procs(void *p)
{
    (void)p;
    for (;;) {
        STARTUPINFOA si = { sizeof si }; PROCESS_INFORMATION pi; char c[] = "cmd.exe /c exit 7"; DWORD code = 0;
        if (CreateProcessA(0, c, 0, 0, FALSE, CREATE_NO_WINDOW, 0, 0, &si, &pi)) { WaitForSingleObject(pi.hProcess, INFINITE); GetExitCodeProcess(pi.hProcess, &code); if (code != 7) wrong("program", code, 0); CloseHandle(pi.hProcess); CloseHandle(pi.hThread); InterlockedIncrement64(&n[5]); }
        Sleep(50); rest(500);
    }
}
static volatile LONG64 last_q;
static DWORD WINAPI clocks(void *p)
{
    LARGE_INTEGER f, q; (void)p; QueryPerformanceFrequency(&f); timeBeginPeriod(1);
    for (int i = 0;; i++) {
        LONG64 l = last_q; QueryPerformanceCounter(&q);
        if (q.QuadPart < l && l - q.QuadPart > f.QuadPart / 100000) wrong("clock went back, us", (l - q.QuadPart) * 1000000 / f.QuadPart, i);
        if (q.QuadPart > l) InterlockedCompareExchange64(&last_q, q.QuadPart, l);
        if (!(i & 1023)) { Sleep(1); InterlockedIncrement64(&n[6]); } else if (light) Sleep(1);
    }
}
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) { return DefWindowProcA(w, m, a, b); }
static DWORD WINAPI draw(void *p)
{
    WNDCLASSA c = { 0, proc, 0, 0, GetModuleHandleA(0), 0, 0, (HBRUSH)(COLOR_WINDOW + 1), 0, "stress" }; MSG m; (void)p; RegisterClassA(&c);
    HWND w = CreateWindowExA(WS_EX_TOPMOST, "stress", "work", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 620, 60, 380, 300, 0, 0, c.hInstance, 0);
    for (int k = 0;; k++) {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        HDC d = GetDC(w), e = CreateCompatibleDC(d); HBITMAP b = CreateCompatibleBitmap(d, 360, 260); HGDIOBJ o = SelectObject(e, b); RECT r = { 0, 0, 360, 260 };
        HBRUSH h = CreateSolidBrush(RGB(k & 255, 80, 200 - (k & 127))); FillRect(e, &r, h); DeleteObject(h);
        char t[80]; int l = snprintf(t, sizeof t, "picture %d", k); for (int i = 0; i < 12; i++) TextOutA(e, 10 + i * 8, 10 + i * 20, t, l);
        BitBlt(d, 0, 0, 360, 260, e, 0, 0, SRCCOPY); SelectObject(e, o); DeleteObject(b); DeleteDC(e); ReleaseDC(w, d); InterlockedIncrement64(&n[7]); Sleep(16);
    }
}
int main(int argc, char **argv)
{
    static const char *names[8] = { "sums", "handed over", "lists", "MB of files", "pages", "programs", "clock", "pictures" }; LONG64 old[8] = { 0 };
    snprintf(dir, sizeof dir, "%s", argc > 1 ? argv[1] : "."); ev[0] = CreateEventA(0, 0, 0, 0); ev[1] = CreateEventA(0, 0, 0, 0); InitializeCriticalSection(&cs);
    head = _aligned_malloc(sizeof *head, 16); InitializeSListHead(head); for (int i = 0; i < 8; i++) { item *a = _aligned_malloc(sizeof *a, 16); a->used = 0; InterlockedPushEntrySList(head, &a->e); }
    const char *mode = argc > 2 ? argv[2] : "heavy"; light = !strcmp(mode, "light"); int mix = !strcmp(mode, "mix");
    CreateThread(0, 0, cpu, 0, 0, 0); for (int i = 0; i < 2; i++) CreateThread(0, 0, ping, (void *)(size_t)i, 0, 0); SetEvent(ev[0]);
    for (int i = 0; i < 3; i++) CreateThread(0, 0, slist, 0, 0, 0); CreateThread(0, 0, files, 0, 0, 0); CreateThread(0, 0, pages, 0, 0, 0); CreateThread(0, 0, procs, 0, 0, 0);
    for (int i = 0; i < 2; i++) CreateThread(0, 0, clocks, 0, 0, 0); CreateThread(0, 0, draw, 0, 0, 0);
    HANDLE com = CreateFileA("\\\\.\\COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0); ULONGLONG t0 = GetTickCount64();
    for (int r = 1;; r++) {
        char l[600]; int k = 0; DWORD got; Sleep(10000);
        if (mix && r % 6 == 0) light = !light;
        if (!strcmp(mode, "crash") && r == 2) {     /* our own Windows, to see what the engine says about it */
            HMODULE nt = GetModuleHandleA("ntdll.dll"); BOOLEAN was; ULONG resp;
            LONG (WINAPI *priv)(ULONG, BOOLEAN, BOOLEAN, BOOLEAN *) = (void *)GetProcAddress(nt, "RtlAdjustPrivilege");
            LONG (WINAPI *hard)(LONG, ULONG, ULONG, void *, ULONG, ULONG *) = (void *)GetProcAddress(nt, "NtRaiseHardError");
            priv(19, TRUE, FALSE, &was); hard((LONG)0xC0000420, 0, 0, 0, 6, &resp);
        }
        k += snprintf(l + k, sizeof l - k, "%5llu s up, %llu s of %s work:", GetTickCount64() / 1000, (GetTickCount64() - t0) / 1000, light ? "light" : "hard");
        for (int i = 0; i < 8; i++) { LONG64 v = n[i]; k += snprintf(l + k, sizeof l - k, " %s %lld", names[i], v - old[i]); old[i] = v; }
        k += snprintf(l + k, sizeof l - k, "; wrong %ld %s\r\n", bad, what); fputs(l, stdout); fflush(stdout); if (com != INVALID_HANDLE_VALUE) WriteFile(com, l, k, &got, 0);
    }
}
