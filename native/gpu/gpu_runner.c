/* Runs an engine DLL from the app's package on the build machine, for a test of the GPU mode.
   In the app the engine loads ANGLE with LoadPackagedLibrary, which only works inside an app package. So this program
   replaces that one import of the DLL by a function that loads the file from this program's own folder.
   Usage: gpu_runner <engine dll> <output text file> qemu-system-x86_64 <args...> */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef int (*qemu_main_fn)(const char *, int, char **);

/* ---- Where does the time go in the graphics library?  UWP_GLPROF=<file>
   Every function of the graphics library that the engine asks for (and D3DCompile, which the library itself asks for) is
   replaced by a small piece of code that measures the time of each call. It changes only the return address, so it works
   for any function whatever its arguments are. */
typedef struct { void *real; char name[60]; volatile LONG64 calls, ticks, max, ticks_seen, calls_seen; } Fn;
static Fn fns[3000];
static volatile LONG nfns;
static BYTE *code; static size_t code_pos;
static LARGE_INTEGER qpf, qpc0;
static FILE *prof;
static CRITICAL_SECTION prof_lock;
static double slow_ms = 60;
typedef struct { void *ret; Fn *f; LONG64 t; int is_d3d; char tgt[12]; size_t size; UINT flags; } Frame;
static __thread Frame frames[32];
static __thread int depth;

static double now_s(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return (double)(t.QuadPart - qpc0.QuadPart) / qpf.QuadPart; }

void *prof_enter(Fn *f, void **ret, void **stackargs, ULONGLONG a2)
{
    Frame *r = &frames[depth++];
    LARGE_INTEGER t;
    r->ret = *ret; r->f = f;
    r->is_d3d = !strcmp(f->name, "D3DCompile");
    if (r->is_d3d) {    /* D3DCompile(src, size, name, defines, include, entry, target, flags1, flags2, ...) */
        r->size = (size_t)a2;
        snprintf(r->tgt, sizeof r->tgt, "%s", (char *)stackargs[6]);
        r->flags = (UINT)(ULONGLONG)stackargs[7];
    }
    QueryPerformanceCounter(&t); r->t = t.QuadPart;
    return f->real;
}

void *prof_leave(void)
{
    LARGE_INTEGER t;
    Frame *r = &frames[--depth];
    Fn *f = r->f;
    LONG64 d;
    double ms;
    QueryPerformanceCounter(&t); d = t.QuadPart - r->t;
    InterlockedIncrement64(&f->calls); InterlockedExchangeAdd64(&f->ticks, d); if (d > f->max) f->max = d;
    ms = d * 1000.0 / qpf.QuadPart;
    if (prof && (ms > slow_ms || (r->is_d3d && ms > 20))) {
        EnterCriticalSection(&prof_lock);
        if (r->is_d3d) fprintf(prof, "%8.2f D3DCompile %s source %zu bytes, flags %x: %.0f ms\n", now_s(), r->tgt, r->size, r->flags, ms);
        else fprintf(prof, "%8.2f slow %s: %.0f ms\n", now_s(), f->name, ms);
        fflush(prof); LeaveCriticalSection(&prof_lock);
    }
    return r->ret;
}

extern char prof_enter_stub[], prof_exit_stub[];
__asm__(
    ".text\n.globl prof_enter_stub\nprof_enter_stub:\n"     /* r10 = Fn, [rsp] = return address */
    " pushq %rcx\n pushq %rdx\n pushq %r8\n pushq %r9\n pushq %r10\n subq $96, %rsp\n"
    " movups %xmm0, 32(%rsp)\n movups %xmm1, 48(%rsp)\n movups %xmm2, 64(%rsp)\n movups %xmm3, 80(%rsp)\n"
    " movq %rdx, %r9\n movq %r10, %rcx\n leaq 136(%rsp), %rdx\n leaq 144(%rsp), %r8\n call prof_enter\n"
    " leaq prof_exit_stub(%rip), %r11\n movq %r11, 136(%rsp)\n movq %rax, %r11\n"
    " movups 32(%rsp), %xmm0\n movups 48(%rsp), %xmm1\n movups 64(%rsp), %xmm2\n movups 80(%rsp), %xmm3\n"
    " addq $96, %rsp\n popq %r10\n popq %r9\n popq %r8\n popq %rdx\n popq %rcx\n jmp *%r11\n"
    ".globl prof_exit_stub\nprof_exit_stub:\n"
    " subq $8, %rsp\n pushq %rax\n subq $48, %rsp\n movups %xmm0, 32(%rsp)\n call prof_leave\n movq %rax, 56(%rsp)\n"
    " movups 32(%rsp), %xmm0\n addq $48, %rsp\n popq %rax\n ret\n");

static void *wrap(void *real, const char *name)
{
    Fn *f;
    BYTE *p;
    int i;
    if (!real || !prof) return real;
    EnterCriticalSection(&prof_lock);
    for (i = 0; i < nfns; i++) if (fns[i].real == real) { LeaveCriticalSection(&prof_lock); return code + 32 * i; }
    if (nfns == 3000) { LeaveCriticalSection(&prof_lock); return real; }
    f = &fns[nfns]; f->real = real; snprintf(f->name, sizeof f->name, "%s", name);
    p = code + 32 * nfns++;
    p[0] = 0x49; p[1] = 0xba; memcpy(p + 2, &f, 8);                          /* mov r10, f */
    { void *t = prof_enter_stub; p[10] = 0x49; p[11] = 0xbb; memcpy(p + 12, &t, 8); }   /* mov r11, prof_enter_stub */
    p[20] = 0x41; p[21] = 0xff; p[22] = 0xe3;                                /* jmp r11 */
    LeaveCriticalSection(&prof_lock);
    return p;
}

static FARPROC (WINAPI *real_egpa)(const char *);
static FARPROC WINAPI my_egpa(const char *n) { FARPROC r = real_egpa(n); return (FARPROC)wrap((void *)r, n); }
static FARPROC WINAPI my_gpa(HMODULE m, LPCSTR n)
{
    FARPROC r = GetProcAddress(m, n);
    if (!r || !prof || (ULONG_PTR)n < 65536) return r;
    if (!strcmp(n, "eglGetProcAddress")) { real_egpa = (void *)r; return (FARPROC)my_egpa; }
    if ((n[0] == 'g' && n[1] == 'l') || !strncmp(n, "egl", 3) || !strcmp(n, "D3DCompile")) return (FARPROC)wrap((void *)r, n);
    return r;
}

static int by_ticks(const void *a, const void *b)
{
    const Fn *x = &fns[*(const int *)a], *y = &fns[*(const int *)b];
    LONG64 d = (y->ticks - y->ticks_seen) - (x->ticks - x->ticks_seen);
    return d > 0 ? 1 : d < 0 ? -1 : 0;
}
static void report(int rows, const char *title)
{
    static int idx[3000];
    int i, n = nfns;
    EnterCriticalSection(&prof_lock);
    for (i = 0; i < n; i++) idx[i] = i;
    qsort(idx, n, sizeof idx[0], by_ticks);
    fprintf(prof, "%8.2f %s:", now_s(), title);
    for (i = 0; i < n && i < rows; i++) {
        Fn *f = &fns[idx[i]];
        double ms = (f->ticks - f->ticks_seen) * 1000.0 / qpf.QuadPart;
        if (ms < 1) break;
        fprintf(prof, " %s %.0f ms/%lld;", f->name, ms, (long long)(f->calls - f->calls_seen));
    }
    fprintf(prof, "\n"); fflush(prof);
    for (i = 0; i < n; i++) { fns[i].ticks_seen = fns[i].ticks; fns[i].calls_seen = fns[i].calls; }
    LeaveCriticalSection(&prof_lock);
}
static DWORD WINAPI reporter(void *u) { (void)u; for (;;) { Sleep(10000); report(7, "last 10 s"); } }
static void prof_total(void)
{
    int i;
    if (!prof) return;
    for (i = 0; i < nfns; i++) { fns[i].ticks_seen = 0; fns[i].calls_seen = 0; }
    report(40, "TOTAL"); prof = NULL;
}
static void prof_start(void)
{
    const char *f = getenv("UWP_GLPROF");
    if (!f || !*f) return;
    QueryPerformanceFrequency(&qpf); QueryPerformanceCounter(&qpc0); InitializeCriticalSection(&prof_lock);
    code = VirtualAlloc(NULL, 3000 * 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    prof = fopen(f, "w"); (void)code_pos;
    if (prof) CreateThread(NULL, 0, reporter, NULL, 0, NULL);
}
static wchar_t dir[MAX_PATH];

static int replace_import(HMODULE m, const char *fn, void *to);

static HMODULE WINAPI load_from_dir(LPCWSTR name, DWORD reserved)
{
    wchar_t p[MAX_PATH * 2];
    HMODULE h;
    (void)reserved;
    swprintf(p, sizeof p / sizeof *p, L"%ls\\%ls", dir, name);
    h = LoadLibraryExW(p, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!h) h = LoadLibraryW(name);
    printf("load %ls: %s (error %lu)\n", name, h ? "ok" : "FAILED", h ? 0 : GetLastError());
    if (h) replace_import(h, "LoadPackagedLibrary", (void *)load_from_dir);   /* ANGLE loads its other half the same way */
    if (h && prof) printf("measuring: %d lookups replaced\n", replace_import(h, "GetProcAddress", (void *)my_gpa));
    fflush(stdout);
    return h;
}

static int replace_import(HMODULE m, const char *fn, void *to)
{
    BYTE *b = (BYTE *)m;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_DATA_DIRECTORY d = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    IMAGE_IMPORT_DESCRIPTOR *i = (IMAGE_IMPORT_DESCRIPTOR *)(b + d.VirtualAddress);
    int n = 0;
    for (; i->Name; i++) {
        IMAGE_THUNK_DATA *o = (IMAGE_THUNK_DATA *)(b + (i->OriginalFirstThunk ? i->OriginalFirstThunk : i->FirstThunk));
        IMAGE_THUNK_DATA *t = (IMAGE_THUNK_DATA *)(b + i->FirstThunk);
        for (; o->u1.AddressOfData; o++, t++) {
            if (o->u1.Ordinal & IMAGE_ORDINAL_FLAG) continue;
            if (t->u1.Function != (ULONGLONG)to && !strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(b + o->u1.AddressOfData))->Name, fn)) {
                DWORD old;
                VirtualProtect(&t->u1.Function, 8, PAGE_READWRITE, &old);
                t->u1.Function = (ULONGLONG)to;
                VirtualProtect(&t->u1.Function, 8, old, &old);
                n++;
            }
        }
    }
    return n;
}

int main(int argc, char **argv)
{
    HMODULE h;
    qemu_main_fn f;
    DWORD t0;
    int rc;
    wchar_t *s;

    if (argc < 4) { printf("usage: gpu_runner engine.dll out.txt qemu-system-x86_64 args...\n"); return 2; }
    MultiByteToWideChar(CP_ACP, 0, argv[1], -1, dir, MAX_PATH);
    for (s = dir; *s; s++) if (*s == L'/') *s = L'\\';
    s = wcsrchr(dir, L'\\');
    if (s) *s = 0; else wcscpy(dir, L".");
    SetDllDirectoryW(dir);
    h = LoadLibraryA(argv[1]);
    if (!h) { printf("could not load %s (error %lu)\n", argv[1], GetLastError()); return 3; }
    printf("imports replaced: %d\n", replace_import(h, "LoadPackagedLibrary", (void *)load_from_dir));
    prof_start();
    if (prof) printf("measuring: %d lookups replaced\n", replace_import(h, "GetProcAddress", (void *)my_gpa));
    f = (qemu_main_fn)GetProcAddress(h, "qemu_dll_main");
    if (!f) { printf("qemu_dll_main not found\n"); return 4; }
    fflush(stdout);
    t0 = GetTickCount();
    rc = f(argv[2], argc - 3, argv + 3);
    prof_total();
    printf("qemu_dll_main returned %d after %.1f s\n", rc, (GetTickCount() - t0) / 1000.0);
    fflush(stdout);
    return rc;
}
