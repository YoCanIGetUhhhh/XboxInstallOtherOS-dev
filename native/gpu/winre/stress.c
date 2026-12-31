/* stress.exe FOLDER [heavy|light|mix|memory|jit|crash|died] : work of all kinds for a small Windows in the engine, until it is stopped. A line every 10 s, also in FOLDER\\log.txt.
   light: most of the time the CPUs have nothing to do; mix: a minute of this, a minute of that; crash: a blue screen after 20 s; died: programs with errors after 10 s, then the same.
   jit: four more threads make new code all the time, run it and check what comes out (like browsers and .NET).
   memory: with six more programs that together need more memory than there is, so Windows takes pages away and writes them to its page file.
   x86_64-w64-mingw32-gcc -O2 -msse2 -mcx16 -static -s -o stress.exe stress.c -lgdi32 -luser32 -lwinmm */
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "jit.h"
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
/* One of six programs: a pattern in its own memory, one in memory that all share, pages that are copied when they are written */
static int worker(int me, int mb)
{
    unsigned s = 4711 + me, m = (unsigned)mb << 18, *a = VirtualAlloc(0, (size_t)mb << 20, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE), errors = 0; ULONGLONG t = GetTickCount64();
    HANDLE f = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, 64 << 20, "Local\\stress"); volatile LONG64 *sh = MapViewOfFile(f, FILE_MAP_ALL_ACCESS, 0, 0, 0);
    if (!a || !sh) { printf("worker %d: no memory\n", me); return 1; }
    for (unsigned i = 0; i < m; i += 1024) { a[i] = i * 31 + me; a[i + 1] = 0; }
    for (unsigned k = 0;; k++) {
        for (int i = 0; i < 20000; i++) {
            unsigned p = (rnd(&s) % (m / 1024)) * 1024;
            if (a[p] != p * 31 + me) { if (errors++ < 5) printf("worker %d: WRONG at %x: %x\n", me, p, a[p]); a[p] = p * 31 + me; }
            a[p + 1]++; unsigned q = rnd(&s) % (8 << 20 >> 4) * 2; InterlockedIncrement64(&sh[q]); InterlockedDecrement64(&sh[q + 1]);
        }
        if (k % 40 == 7) SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
        if (k % 50 == 9) { volatile char *c = MapViewOfFile(f, FILE_MAP_COPY, 0, 0, 4 << 20); if (c) { for (int i = 0; i < 4 << 20; i += 4096) c[i + 64] = (char)i; UnmapViewOfFile((void *)c); } }
        if (k % 30 == 3) { DWORD old; VirtualProtect(a + (m / 2), 1 << 20, PAGE_READONLY, &old); if (a[m / 2] != m / 2 * 31 + me) errors++; VirtualProtect(a + (m / 2), 1 << 20, PAGE_READWRITE, &old); }
        if (GetTickCount64() - t > 60000) { t = GetTickCount64(); printf("worker %d: %u rounds, %u wrong\n", me, k, errors); fflush(stdout); }
        if (errors > 1000) return 2;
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
/* What single things cost, before the other threads begin */
static HANDLE com;
static void say(const char *l) { DWORD got; fputs(l, stdout); fflush(stdout); if (com != INVALID_HANDLE_VALUE) { WriteFile(com, l, (DWORD)strlen(l), &got, 0); FlushFileBuffers(com); } }
static HANDLE b1, b2; static volatile LONG stop;
static DWORD WINAPI answer(void *p) { (void)p; while (!stop) { WaitForSingleObject(b1, INFINITE); SetEvent(b2); } return 0; }
#define COST(name, times, code) do { LARGE_INTEGER a_, b_; LONG64 k_ = 0; QueryPerformanceCounter(&a_); do { for (int i_ = 0; i_ < (times); i_++) { code; } k_ += (times); QueryPerformanceCounter(&b_); } while (b_.QuadPart - a_.QuadPart < f.QuadPart / 3); \
    snprintf(l, sizeof l, "cost: %-34s %9.0f ns\r\n", name, (b_.QuadPart - a_.QuadPart) * 1e9 / f.QuadPart / k_); say(l); } while (0)
static void costs(void)
{
    LARGE_INTEGER f, q; char l[200], b[4096], fn[MAX_PATH]; DWORD got; unsigned long long t0, t1; HANDLE e = CreateEventA(0, 0, 0, 0), t, h; void *v; static volatile int sum;
    QueryPerformanceFrequency(&f); t0 = __builtin_ia32_rdtsc(); Sleep(200); t1 = __builtin_ia32_rdtsc();
    snprintf(l, sizeof l, "clock: %lld per second, time stamp counter about %.0f MHz\r\n", f.QuadPart, (t1 - t0) / 0.2e6); say(l);
    COST("asking for the time", 1000, QueryPerformanceCounter(&q)); COST("rdtsc", 1000, sum += (int)__builtin_ia32_rdtsc());
    COST("a small call of Windows (event)", 1000, SetEvent(e)); COST("a small call (does not wait)", 1000, WaitForSingleObject(e, 0)); COST("giving up the turn", 1000, SwitchToThread());
    b1 = CreateEventA(0, 0, 0, 0); b2 = CreateEventA(0, 0, 0, 0); t = CreateThread(0, 0, answer, 0, 0, 0); COST("question to another thread", 100, (SetEvent(b1), WaitForSingleObject(b2, INFINITE))); stop = 1; SetEvent(b1); WaitForSingleObject(t, 1000);
    COST("a page of memory", 1, { v = VirtualAlloc(0, 1 << 20, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); for (int j = 0; j < 1 << 20; j += 4096) ((char *)v)[j] = 1; VirtualFree(v, 0, MEM_RELEASE); k_ += 255; });
    snprintf(fn, sizeof fn, "%s\\c.bin", dir); h = CreateFileA(fn, GENERIC_READ | GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); memset(b, 1, sizeof b); WriteFile(h, b, sizeof b, &got, 0);
    COST("4 KB of a file from memory", 100, { SetFilePointer(h, 0, 0, FILE_BEGIN); ReadFile(h, b, sizeof b, &got, 0); }); CloseHandle(h);
    COST("a program", 1, { STARTUPINFOA si = { sizeof si }; PROCESS_INFORMATION pi; char c[] = "cmd.exe /c exit 7"; if (CreateProcessA(0, c, 0, 0, FALSE, CREATE_NO_WINDOW, 0, 0, &si, &pi)) { WaitForSingleObject(pi.hProcess, INFINITE); CloseHandle(pi.hProcess); CloseHandle(pi.hThread); } });
}
/* The disk itself, past the memory that Windows has for files: @depth requests at the same time for some seconds */
static void disk(HANDLE h, const char *name, int size, int depth, int any, int write, LONG64 whole)
{
    static struct { OVERLAPPED o; char *b; } q[32]; HANDLE ev[32]; LARGE_INTEGER f, a, b; LONG64 k = 0, at = 0; unsigned s = 12345; char l[200]; QueryPerformanceFrequency(&f); DWORD got; int open = 0, end = 0;
    for (int i = 0; i < depth; i++) { if (!q[i].b) { q[i].b = VirtualAlloc(0, 1 << 20, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); q[i].o.hEvent = CreateEventA(0, 1, 0, 0); memset(q[i].b, i + 1, 1 << 20); } ev[i] = q[i].o.hEvent; ResetEvent(ev[i]); }
    QueryPerformanceCounter(&a);
    for (int i = 0; !end || open; ) {
        if (open < depth && !end) i = open; else { i = WaitForMultipleObjects(depth, ev, FALSE, INFINITE) - WAIT_OBJECT_0; if (i < 0 || i >= depth) { say("disk: waiting failed\r\n"); return; } if (!GetOverlappedResult(h, &q[i].o, &got, TRUE) || got != (DWORD)size) { snprintf(l, sizeof l, "disk: %s: error %lu\r\n", name, GetLastError()); say(l); return; } ResetEvent(ev[i]); k++; open--; QueryPerformanceCounter(&b); end = b.QuadPart - a.QuadPart > f.QuadPart * 6 || (whole < 0 && at >= -whole); if (end) { ev[i] = ev[depth - 1]; /* only wait for the others */ for (int j = 0; j < depth; j++) if (ev[j] == q[i].o.hEvent) ev[j] = ev[0]; } }
        if (end) { if (!open) break; int left = 0; for (int j = 0; j < depth; j++) if (j != i && !HasOverlappedIoCompleted(&q[j].o)) left++; for (int j = 0; j < depth; j++) if (j != i && WaitForSingleObject(q[j].o.hEvent, 5000) == WAIT_OBJECT_0) k++; break; }
        LONG64 w = whole < 0 ? -whole : whole, o = any ? (LONG64)(rnd(&s) % (unsigned)(w / size)) * size : at % w; at += size; q[i].o.Offset = (DWORD)o; q[i].o.OffsetHigh = (DWORD)(o >> 32);
        if (!(write ? WriteFile(h, q[i].b, size, 0, &q[i].o) : ReadFile(h, q[i].b, size, 0, &q[i].o)) && GetLastError() != ERROR_IO_PENDING) { snprintf(l, sizeof l, "disk: %s: error %lu at %lld\r\n", name, GetLastError(), o); say(l); return; }
        open++;
    }
    QueryPerformanceCounter(&b); double t = (double)(b.QuadPart - a.QuadPart) / f.QuadPart;
    snprintf(l, sizeof l, "disk: %-40s %8.0f requests/s, %7.1f MB/s, %6.0f us each\r\n", name, k / t, k * (double)size / t / 1e6, t * 1e6 * depth / k); say(l);
}
static void disks(void)
{
    char fn[MAX_PATH], l[200]; LONG64 z = 384ll << 20; LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f); snprintf(fn, sizeof fn, "%s\\d.bin", dir);
    HANDLE h = CreateFileA(fn, GENERIC_READ | GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_FLAG_NO_BUFFERING | FILE_FLAG_OVERLAPPED, 0); if (h == INVALID_HANDLE_VALUE) { say("disk: no file\r\n"); return; }
    disk(h, "a new file, 1 MB", 1 << 20, 1, 0, 1, -z);
    for (int r = 0; r < 2; r++) {
        disk(h, "read in order, 1 MB", 1 << 20, 1, 0, 0, z); disk(h, "read in order, 64 KB", 65536, 1, 0, 0, z); disk(h, "read anywhere, 4 KB", 4096, 1, 1, 0, z); disk(h, "read anywhere, 4 KB, 8 at once", 4096, 8, 1, 0, z); disk(h, "read anywhere, 32 KB, 4 at once", 32768, 4, 1, 0, z);
        disk(h, "write anywhere, 4 KB", 4096, 1, 1, 1, z); disk(h, "write anywhere, 4 KB, 8 at once", 4096, 8, 1, 1, z);
        char d[MAX_PATH], *buf = VirtualAlloc(0, 65536, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); DWORD got; memset(buf, 7, 65536); snprintf(d, sizeof d, "%s\\many%d", dir, r); CreateDirectoryA(d, 0); QueryPerformanceCounter(&a);
        for (int i = 0; i < 2000; i++) { snprintf(fn, sizeof fn, "%s\\%d.txt", d, i); HANDLE x = CreateFileA(fn, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); WriteFile(x, buf, 6000 + i * 7, &got, 0); CloseHandle(x); }
        QueryPerformanceCounter(&b); snprintf(l, sizeof l, "disk: 2000 small files written: %.2f s\r\n", (double)(b.QuadPart - a.QuadPart) / f.QuadPart); say(l); QueryPerformanceCounter(&a);
        for (int i = 0; i < 2000; i++) { snprintf(fn, sizeof fn, "%s\\%d.txt", d, i * 7 % 2000); HANDLE x = CreateFileA(fn, GENERIC_READ, 0, 0, OPEN_EXISTING, FILE_FLAG_NO_BUFFERING, 0); ReadFile(x, buf, 65536, &got, 0); CloseHandle(x); }
        QueryPerformanceCounter(&b); snprintf(l, sizeof l, "disk: 2000 small files read: %.2f s\r\n", (double)(b.QuadPart - a.QuadPart) / f.QuadPart); say(l);
    }
    CloseHandle(h); say("disk: done\r\n");
}
static jit J[4];
static DWORD WINAPI jits(void *p)
{
    int k = (int)(size_t)p; jit *j = &J[k]; if (!jinit(j, 4096 << (k & 1), k % 3, 1234567 + k * 77)) { wrong("no memory for code", k, 0); return 0; }
    for (uint64_t o = 0;; ) { uint32_t b = j->bad; jwork(j, 1 + k, 200000, 20000); InterlockedAdd64(&n[4], (LONG64)(j->made - o)); o = j->made; if (j->bad != b) { InterlockedIncrement(&bad); snprintf(what, sizeof what, "code: %s", j->what); } rest(100); }
}
int main(int argc, char **argv)
{
    static const char *names[8] = { "sums", "handed over", "lists", "MB of files", "pages", "programs", "clock", "pictures" }; LONG64 old[8] = { 0 };
    if (argc > 3 && !strcmp(argv[2], "worker")) return worker(atoi(argv[3]), argc > 4 ? atoi(argv[4]) : 300);
    if (argc > 2 && !strcmp(argv[2], "fault")) { volatile int *z = (int *)(size_t)(argc - 3); SetErrorMode(3); *z = 1; }
    if (argc > 2 && !strcmp(argv[2], "fail")) { SetErrorMode(3); asm volatile("int $0x29" :: "c"(7)); }
    snprintf(dir, sizeof dir, "%s", argc > 1 ? argv[1] : "."); ev[0] = CreateEventA(0, 0, 0, 0); ev[1] = CreateEventA(0, 0, 0, 0); InitializeCriticalSection(&cs);
    head = _aligned_malloc(sizeof *head, 16); InitializeSListHead(head); for (int i = 0; i < 8; i++) { item *a = _aligned_malloc(sizeof *a, 16); a->used = 0; InterlockedPushEntrySList(head, &a->e); }
    const char *mode = argc > 2 ? argv[2] : "heavy"; light = !strcmp(mode, "light"); int mix = !strcmp(mode, "mix");
    char lf[MAX_PATH]; snprintf(lf, sizeof lf, "%s\\log.txt", dir); com = CreateFileA(lf, GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_FLAG_WRITE_THROUGH, 0); costs();
    if (!strcmp(mode, "disk")) { disks(); for (;;) Sleep(10000); }
    if (!strcmp(mode, "memory")) {
        MEMORYSTATUSEX ms = { sizeof ms }; GlobalMemoryStatusEx(&ms); int each = (int)(((ms.ullAvailPhys >> 20) + 250) / 6);
        snprintf(what, sizeof what, "memory: %llu MB, %llu free, with page file %llu MB; six programs with %d MB each\r\n", ms.ullTotalPhys >> 20, ms.ullAvailPhys >> 20, ms.ullTotalPageFile >> 20, each); say(what); what[0] = 0;
        for (int i = 0; i < 6; i++) { char c[MAX_PATH + 80], me[MAX_PATH]; STARTUPINFOA si = { sizeof si }; PROCESS_INFORMATION pi; GetModuleFileNameA(0, me, sizeof me); snprintf(c, sizeof c, "%s x worker %d %d", me, i, each); CreateProcessA(0, c, 0, 0, TRUE, 0, 0, 0, &si, &pi); }
    }
    CreateThread(0, 0, cpu, 0, 0, 0); for (int i = 0; i < 2; i++) CreateThread(0, 0, ping, (void *)(size_t)i, 0, 0); SetEvent(ev[0]);
    for (int i = 0; i < 3; i++) CreateThread(0, 0, slist, 0, 0, 0); CreateThread(0, 0, files, 0, 0, 0); CreateThread(0, 0, pages, 0, 0, 0); CreateThread(0, 0, procs, 0, 0, 0);
    for (int i = 0; i < 2; i++) CreateThread(0, 0, clocks, 0, 0, 0); CreateThread(0, 0, draw, 0, 0, 0);
    if (!strcmp(mode, "jit")) for (int i = 0; i < 4; i++) CreateThread(0, 0, jits, (void *)(size_t)i, 0, 0);
    ULONGLONG t0 = GetTickCount64();
    for (int r = 1;; r++) {
        char l[600]; int k = 0; Sleep(10000);
        if (mix && r % 6 == 0) light = !light;
        if (!strcmp(mode, "died") && r == 1) {      /* two programs with an error, then the end of a program that Windows cannot do without */
            for (int i = 0; i < 2; i++) { char c[MAX_PATH + 80], me[MAX_PATH]; STARTUPINFOA si = { sizeof si }; PROCESS_INFORMATION pi; GetModuleFileNameA(0, me, sizeof me); snprintf(c, sizeof c, "%s x %s", me, i ? "fail" : "fault"); CreateProcessA(0, c, 0, 0, TRUE, 0, 0, 0, &si, &pi); }
        }
        if (!strcmp(mode, "died") && r == 2) {
            HMODULE nt = GetModuleHandleA("ntdll.dll"); BOOLEAN was; LONG (WINAPI *priv)(ULONG, BOOLEAN, BOOLEAN, BOOLEAN *) = (void *)GetProcAddress(nt, "RtlAdjustPrivilege");
            LONG (WINAPI *crit)(BOOLEAN, BOOLEAN *, BOOLEAN) = (void *)GetProcAddress(nt, "RtlSetProcessIsCritical"); priv(20, TRUE, FALSE, &was); crit(TRUE, 0, FALSE); ExitProcess(0xc0000005);
        }
        if (!strcmp(mode, "crash") && r == 2) {     /* our own Windows, to see what the engine says about it */
            HMODULE nt = GetModuleHandleA("ntdll.dll"); BOOLEAN was; ULONG resp;
            LONG (WINAPI *priv)(ULONG, BOOLEAN, BOOLEAN, BOOLEAN *) = (void *)GetProcAddress(nt, "RtlAdjustPrivilege");
            LONG (WINAPI *hard)(LONG, ULONG, ULONG, void *, ULONG, ULONG *) = (void *)GetProcAddress(nt, "NtRaiseHardError");
            priv(19, TRUE, FALSE, &was); hard((LONG)0xC0000420, 0, 0, 0, 6, &resp);
        }
        k += snprintf(l + k, sizeof l - k, "%5llu s up, %llu s of %s work:", GetTickCount64() / 1000, (GetTickCount64() - t0) / 1000, light ? "light" : "hard");
        for (int i = 0; i < 8; i++) { LONG64 v = n[i]; k += snprintf(l + k, sizeof l - k, " %s %lld", names[i], v - old[i]); old[i] = v; }
        k += snprintf(l + k, sizeof l - k, "; wrong %ld %s\r\n", bad, what); say(l);
    }
}
