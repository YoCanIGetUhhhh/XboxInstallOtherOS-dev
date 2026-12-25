/* What does it cost to show single pages of a memory section at any address? */
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <psapi.h>
#include <stdio.h>
#include <stdlib.h>
#ifndef MEM_RESERVE_PLACEHOLDER
#define MEM_RESERVE_PLACEHOLDER 0x40000
#define MEM_REPLACE_PLACEHOLDER 0x4000
#define MEM_PRESERVE_PLACEHOLDER 2
#endif
typedef void *(WINAPI *VA2)(HANDLE, void *, SIZE_T, ULONG, ULONG, void *, ULONG);
typedef void *(WINAPI *MV3)(HANDLE, HANDLE, void *, ULONG64, SIZE_T, ULONG, ULONG, void *, ULONG);
typedef BOOL (WINAPI *UV2)(HANDLE, void *, ULONG);
static VA2 va2; static MV3 mv3; static UV2 uv2; static HANDLE sec, me; static double fr;
static double now(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart / fr; }
static unsigned long long rs = 88172645463325252ull;
static unsigned long long rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
static void mem(const char *s) { PROCESS_MEMORY_COUNTERS_EX c = { sizeof c }; GetProcessMemoryInfo(me, (void *)&c, sizeof c); printf("   memory %s: private %.1f MB, working set %.1f MB, nonpaged pool %.2f MB, paged pool %.2f MB\n", s, c.PrivateUsage / 1048576., c.WorkingSetSize / 1048576., c.QuotaNonPagedPoolUsage / 1048576., c.QuotaPagedPoolUsage / 1048576.); }
#define N 50000
static char *win, *addr[N]; static unsigned off[N]; static volatile LONG faults; static double tmap;
static int map1(char *p, unsigned page, int prot) { if (!VirtualFree(p, 4096, MEM_RELEASE | MEM_PRESERVE_PLACEHOLDER)) return 1; return mv3(sec, me, p, (ULONG64)page * 4096, 4096, MEM_REPLACE_PLACEHOLDER, prot, NULL, 0) ? 0 : 2; }
static char *hwin; static unsigned hpage;
static LONG CALLBACK veh(PEXCEPTION_POINTERS i)
{
    char *a = (char *)i->ExceptionRecord->ExceptionInformation[1];
    if (i->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
    faults++;
    if (hwin && a >= hwin && a < hwin + (1ull << 32)) { double t = now(); map1((char *)((size_t)a & ~4095ull), hpage++, PAGE_READWRITE); tmap += now() - t; return EXCEPTION_CONTINUE_EXECUTION; }
    i->ContextRecord->Rip += 3;         /* over the MOV */
    return EXCEPTION_CONTINUE_EXECUTION;
}
static DWORD WINAPI worker(void *u) { char *w = u; unsigned x = (unsigned)(size_t)u; for (int i = 0; i < 20000; i++) { x = x * 1664525 + 1013904223; map1(w + (size_t)i * 8192, x >> 13 & 0x3ffff, PAGE_READWRITE); w[(size_t)i * 8192]++; } return 0; }
static DWORD WINAPI spin(void *u) { for (;;) YieldProcessor(); return 0; }
int main(void)
{
    LARGE_INTEGER f; double t, t1; HMODULE k = GetModuleHandleW(L"kernelbase.dll"); int bad = 0; char *ram; DWORD old;
    QueryPerformanceFrequency(&f); fr = f.QuadPart; me = GetCurrentProcess();
    for (int app = 1; app >= 0; app--) {
        va2 = (VA2)GetProcAddress(k, app ? "VirtualAlloc2FromApp" : "VirtualAlloc2"); mv3 = (MV3)GetProcAddress(k, app ? "MapViewOfFile3FromApp" : "MapViewOfFile3"); uv2 = (UV2)GetProcAddress(k, "UnmapViewOfFile2");
        printf("%s: VirtualAlloc2 %p MapViewOfFile3 %p UnmapViewOfFile2 %p\n", app ? "for apps" : "normal", va2, mv3, uv2);
    }
    mem("at the start"); t = now(); sec = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 3u << 30, NULL); printf("section of 3 GB: %p error %lu, %.2f ms\n", sec, GetLastError(), 1e3 * (now() - t)); mem("with the section");
    t = now(); ram = mv3(sec, me, NULL, 0, 0, 0, PAGE_READWRITE, NULL, 0); printf("all of it in one piece: %p, %.2f ms\n", ram, 1e3 * (now() - t));
    t = now(); for (size_t i = 0; i < 1u << 30; i += 4096) ram[i] = 1; printf("first touch of 1 GB: %.3f us per page\n", 1e6 * (now() - t) / 262144);
    t = now(); win = va2(me, NULL, 1ull << 40, MEM_RESERVE | MEM_RESERVE_PLACEHOLDER, PAGE_NOACCESS, NULL, 0); printf("1 TB of addresses: %p error %lu, %.2f ms\n", win, GetLastError(), 1e3 * (now() - t)); mem("with the addresses");
    if (!win) return 1;
    for (int mode = 0; mode < 2; mode++) {
        size_t base = mode ? 1ull << 39 : 0; for (int i = 0; i < N; i++) { addr[i] = win + base + (mode ? (rnd() & 0x3ffffff) * 4096 : (size_t)i * 4096); off[i] = rnd() & 0x3ffff; }
        bad = 0; t = now(); for (int i = 0; i < N; i++) bad += map1(addr[i], off[i], PAGE_READWRITE) != 0; printf("%s: map %d single pages: %.3f us each, failed %d\n", mode ? "all over 256 GB" : "one behind the other", N, 1e6 * (now() - t) / N, bad); mem("");
        t = now(); for (int i = 0; i < N; i++) if (*(volatile char *)addr[i] != 1) bad++; printf("   first access %.3f us, wrong %d\n", 1e6 * (now() - t) / N, bad);
        t = now(); for (int i = 0; i < N; i++) VirtualProtect(addr[i], 4096, PAGE_READONLY, &old); t1 = now(); for (int i = 0; i < N; i++) VirtualProtect(addr[i], 4096, PAGE_READWRITE, &old); printf("   read-only %.3f us, writable %.3f us\n", 1e6 * (t1 - t) / N, 1e6 * (now() - t1) / N);
        for (int i = 0; i < N; i++) *(volatile char *)addr[i] = 1;
        t = now(); for (int i = 0; i < N; i++) bad += !uv2(me, addr[i], MEM_PRESERVE_PLACEHOLDER); printf("   unmap %.3f us, failed %d\n", 1e6 * (now() - t) / N, bad); mem("afterwards");
    }
    AddVectoredExceptionHandler(1, veh); { char *p = win + (3ull << 38); t = now(); for (int i = 0; i < 100000; i++) __asm__ volatile("movb (%0), %%al\n nop\n" : : "r"(p) : "rax"); printf("exception (read, go on behind it): %.3f us, %ld of them\n", 1e6 * (now() - t) / 100000, faults); }
    faults = 0; hwin = win + (3ull << 38); { t = now(); for (int i = 0; i < 20000; i++) hwin[(size_t)i * 4096] += 1; printf("access, exception, map, access again: %.3f us, of that mapping %.3f; %ld exceptions\n", 1e6 * (now() - t) / 20000, 1e6 * tmap / 20000, faults); }
    { HANDLE h[3]; t = now(); for (int i = 0; i < 3; i++) h[i] = CreateThread(0, 0, worker, win + (1ull << 38) + ((size_t)i << 32), 0, 0); WaitForMultipleObjects(3, h, TRUE, INFINITE); printf("three threads at once, map and touch: %.3f us per page and thread\n", 1e6 * (now() - t) / 20000); mem("");}
    { char *q = VirtualAlloc(NULL, 1ull << 32, MEM_RESERVE, PAGE_READWRITE); t = now(); for (int i = 0; i < N; i++) VirtualAlloc(q + (size_t)i * 8192, 4096, MEM_COMMIT, PAGE_READWRITE); t1 = now(); printf("private memory: commit %.3f us", 1e6 * (t1 - t) / N); for (int i = 0; i < N; i++) q[(size_t)i * 8192] = 1; t = now(); printf(", first touch %.3f us", 1e6 * (t - t1) / N); for (int i = 0; i < N; i++) VirtualFree(q + (size_t)i * 8192, 4096, MEM_DECOMMIT); printf(", decommit %.3f us\n", 1e6 * (now() - t) / N); }
    { HANDLE h = CreateThread(0, 0, spin, 0, 0, 0); CONTEXT c = { .ContextFlags = CONTEXT_CONTROL }; Sleep(20); t = now(); for (int i = 0; i < 2000; i++) { SuspendThread(h); GetThreadContext(h, &c); ResumeThread(h); } printf("where is a thread (suspend, look, resume): %.3f us\n", 1e6 * (now() - t) / 2000); }
    return 0;
}
