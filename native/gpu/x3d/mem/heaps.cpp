// heaps.exe : what HeapSummary says and how long it takes, with much memory in small and large pieces
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>
struct Sum { DWORD cb; SIZE_T allocated, committed, reserved, most; };
static double ms() { LARGE_INTEGER f, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); return t.QuadPart * 1000.0 / f.QuadPart; }
static void show(const char *what)
{
    typedef BOOL (WINAPI *F)(HANDLE, DWORD, Sum *); static F f = (F)(void *)GetProcAddress(GetModuleHandleW(L"kernelbase.dll"), "HeapSummary");
    HANDLE h[64]; DWORD n = GetProcessHeaps(64, h); printf("%s: %lu heaps, HeapSummary %s\n", what, n, f ? "is there" : "is missing"); if (!f) return;
    for (DWORD i = 0; i < n && i < 64; i++) { Sum s = {}; s.cb = sizeof s; double t = ms(); BOOL ok = f(h[i], 0, &s); t = ms() - t; ULONG kind = 0; HeapQueryInformation(h[i], HeapCompatibilityInformation, &kind, sizeof kind, NULL); printf("  heap %lu: ok %d, allocated %.1f MB, committed %.1f MB, reserved %.1f MB, kind %lu, %.2f ms\n", i, ok, s.allocated / 1048576.0, s.committed / 1048576.0, s.reserved / 1048576.0, kind, t); }
    MEMORY_BASIC_INFORMATION m; char *p = NULL, *base = NULL; size_t sum = 0; int count = 0; double t = ms(); std::vector<double> big; auto end = [&] { if (sum >> 20) { big.push_back(sum / 1048576.0); } };
    while (VirtualQuery(p, &m, sizeof m) == sizeof m) { if (m.State != MEM_FREE && m.AllocationBase != base) { end(); base = (char *)m.AllocationBase; sum = 0; } if (m.State == MEM_COMMIT && m.Type == MEM_PRIVATE) sum += m.RegionSize; p = (char *)m.BaseAddress + m.RegionSize; count++; } end();
    printf("  areas over 1 MB (%d looks, %.1f ms):", count, ms() - t); for (double b : big) printf(" %.1f", b); printf("\n"); fflush(stdout);
}
int main()
{
    show("at the start"); std::vector<void *> v; unsigned seed = 1; auto rnd = [&] { seed = seed * 1103515245 + 12345; return seed >> 8; };
    for (size_t sum = 0; sum < 300u << 20;) { size_t n = 100 + rnd() % 6000; void *p = malloc(n); memset(p, 1, n); v.push_back(p); sum += n; } show("300 MB in small pieces");
    for (size_t sum = 0; sum < 300u << 20;) { size_t n = 20000 + rnd() % 200000; void *p = malloc(n); memset(p, 1, n); v.push_back(p); sum += n; } show("300 MB more in pieces up to 220 KB");
    auto compact = [&] { HANDLE a[64]; DWORD n = GetProcessHeaps(64, a); double t = ms(); for (DWORD i = 0; i < n; i++) HeapCompact(a[i], 0); printf("HeapCompact: %.1f ms\n", ms() - t); }; compact();
    for (size_t i = 0; i < v.size(); i++) if (rnd() % 2) { free(v[i]); v[i] = NULL; } show("half of the pieces are free again"); compact(); show("after that"); compact();
    for (size_t i = 0; i < v.size(); i++) if (rnd() % 100) { free(v[i]); v[i] = NULL; } show("99 of 100 pieces are free again");
    struct { DWORD version, flags; } h = { 1, 0 }; double t = ms(); BOOL ok = HeapSetInformation(NULL, (HEAP_INFORMATION_CLASS)3, &h, sizeof h); printf("HeapOptimizeResources: %d, %.1f ms\n", ok, ms() - t); show("after that");
    HANDLE a[64]; DWORD n = GetProcessHeaps(64, a); t = ms(); for (DWORD i = 0; i < n; i++) HeapCompact(a[i], 0); printf("HeapCompact: %.1f ms\n", ms() - t); show("after HeapCompact");
}
