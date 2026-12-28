/* Runs an engine DLL from the app's package on the build machine, for a test of the GPU mode.
   In the app the engine loads ANGLE with LoadPackagedLibrary, which only works inside an app package. So this program
   replaces that one import of the DLL by a function that loads the file from this program's own folder.
   Usage: gpu_runner <engine dll> <output text file> qemu-system-x86_64 <args...> */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef int (*qemu_main_fn)(const char *, int, char **);

/* UWP_JOB_MB=<n>: no more memory than an app gets on the Xbox (all memory of this process together) */
static HANDLE mem_job;
static void limit_memory(void)
{
    const char *e = getenv("UWP_JOB_MB");
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION j = { 0 };
    if (!e || atoi(e) <= 0) return;
    mem_job = CreateJobObjectW(NULL, NULL);
    j.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_JOB_MEMORY;
    j.JobMemoryLimit = (SIZE_T)atoi(e) << 20;
    if (!SetInformationJobObject(mem_job, JobObjectExtendedLimitInformation, &j, sizeof j) || !AssignProcessToJobObject(mem_job, GetCurrentProcess()))
        printf("memory limit: refused, error %lu\n", GetLastError());
    else printf("memory limit: %s MB\n", e);
    fflush(stdout);
}
static void memory_peak(void)
{
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION j = { 0 };
    if (mem_job && QueryInformationJobObject(mem_job, JobObjectExtendedLimitInformation, &j, sizeof j, NULL))
        printf("memory: %d MB at the most\n", (int)(j.PeakJobMemoryUsed >> 20));
    fflush(stdout);
}
/* What the app does once a second: it tells the engine how much memory is in use */
static DWORD WINAPI memory_teller(void *engine)
{
    void (*tell)(int, int) = (void *)GetProcAddress((HMODULE)engine, "qemu_dll_memory");
    typedef struct { DWORD cb, pf; SIZE_T v[9]; } Counters;    /* PROCESS_MEMORY_COUNTERS_EX: the last one is PrivateUsage */
    BOOL (WINAPI *info)(HANDLE, void *, DWORD) = (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "K32GetProcessMemoryInfo");
    const char *e = getenv("UWP_JOB_MB");
    printf("memory: the engine %s the numbers of the app\n", tell ? "takes" : "does not take"); fflush(stdout);
    while (tell && info && e) {
        Counters c = { sizeof c };
        if (info(GetCurrentProcess(), &c, sizeof c)) tell((int)(c.v[8] >> 20) + 60, atoi(e));
        Sleep(1000);
    }
    return 0;
}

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
typedef struct { void *ret; Fn *f; LONG64 t; int is_d3d; char tgt[12]; size_t size; UINT flags; const void *src; void **code; } Frame;
static __thread Frame frames[32];
static __thread int depth;

static double now_s(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return (double)(t.QuadPart - qpc0.QuadPart) / qpf.QuadPart; }

/* UWP_GLMSG=1: the messages of the graphics library (errors with their reason), each different one once and with a count at the end */
static struct { char *text; long n; } msgs[400];
static int nmsgs, want_msgs;
static void *(*p_curctx)(void);
static void (*p_enable)(unsigned), (*p_dbgcb)(void *, void *), (*p_dbgctl)(unsigned, unsigned, unsigned, int, void *, unsigned char);
static void gl_message(unsigned source, unsigned type, unsigned id, unsigned severity, int len, const char *m, const void *u)
{
    int i;
    (void)source; (void)id; (void)len; (void)u;
    if (type == 0x8251 && severity == 0x826B) return;      /* OTHER, NOTIFICATION */
    for (i = 0; i < nmsgs; i++) if (!strcmp(msgs[i].text, m)) { msgs[i].n++; return; }
    if (nmsgs == 400 || !prof) return;
    msgs[nmsgs].text = _strdup(m); msgs[nmsgs++].n = 1;
    fprintf(prof, "%8.2f message (type %x, severity %x): %.500s\n", now_s(), type, severity, m); fflush(prof);
}
/* UWP_GLERR=1: ask for errors after every call, print the first ones of each function and count them */
static unsigned (*p_geterror)(void);
static void (*p_getint)(unsigned, int *);
static int want_err;
static struct { char fn[60]; unsigned e; long n; } errs[200];
static int nerrs;
static void check_error(const char *fn)
{
    unsigned e = p_geterror ? p_geterror() : 0;
    int i, prog = 0;
    if (!e || !prof) return;
    for (i = 0; i < nerrs; i++) if (errs[i].e == e && !strcmp(errs[i].fn, fn)) break;
    if (i == nerrs) { if (nerrs == 200) return; nerrs++; snprintf(errs[i].fn, sizeof errs[i].fn, "%s", fn); errs[i].e = e; }
    if (++errs[i].n <= 12 && now_s() > 20) {
        if (p_getint) p_getint(0x8B8D, &prog);
        fprintf(prof, "%8.2f error %x after %s, program %d\n", now_s(), e, fn, prog); fflush(prof);
    }
}
static void new_context(void)
{
    static void *seen[4096]; static int n;
    void *c = p_curctx ? p_curctx() : NULL;
    int i;
    if (!c || !p_enable || !p_dbgcb) return;
    for (i = 0; i < n; i++) if (seen[i] == c) return;
    if (n < 4096) seen[n++] = c;
    p_enable(0x92E0); p_enable(0x8242); p_dbgcb((void *)gl_message, NULL);
    if (p_dbgctl) p_dbgctl(0x1100, 0x1100, 0x1100, 0, NULL, 1);
}

/* UWP_SHADERS=<seconds>: keep what the graphics library compiles after so many seconds, and the result */
typedef HRESULT (WINAPI *disas_fn)(const void *, size_t, UINT, const char *, void **);
static disas_fn p_disas;
static int shader_from = -1, nshaders;
static void save_shader(const Frame *r)
{
    char path[MAX_PATH];
    FILE *o;
    void ***blob = r->code ? *r->code : NULL, ***text = NULL;
    if (shader_from < 0 || now_s() < shader_from || nshaders >= 60 || !getenv("UWP_SHOTS")) return;
    snprintf(path, sizeof path, "%s/shader-%02d.txt", getenv("UWP_SHOTS"), nshaders++);
    if (!(o = fopen(path, "wb"))) return;
    fprintf(o, "// %s, %.2f s\n", r->tgt, now_s()); fwrite(r->src, 1, r->size, o);
    if (blob && p_disas) {     /* ID3DBlob: 3 = GetBufferPointer, 4 = GetBufferSize */
        const void *c = ((void *(WINAPI *)(void *))(*blob)[3])(blob);
        size_t n = ((size_t (WINAPI *)(void *))(*blob)[4])(blob);
        if (SUCCEEDED(p_disas(c, n, 0, NULL, (void **)&text)) && text) {
            fprintf(o, "\n// ---- result\n"); fputs(((char *(WINAPI *)(void *))(*text)[3])(text), o);
        }
    }
    fclose(o);
}

void *prof_enter(Fn *f, void **ret, void **stackargs, ULONGLONG a2, const void *a1)
{
    Frame *r = &frames[depth++];
    LARGE_INTEGER t;
    r->ret = *ret; r->f = f;
    r->is_d3d = !strcmp(f->name, "D3DCompile");
    if (r->is_d3d) {    /* D3DCompile(src, size, name, defines, include, entry, target, flags1, flags2, ...) */
        r->size = (size_t)a2;
        snprintf(r->tgt, sizeof r->tgt, "%s", (char *)stackargs[6]);
        r->flags = (UINT)(ULONGLONG)stackargs[7];
        r->src = a1; r->code = (void **)stackargs[9];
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
    if (want_msgs && !strcmp(f->name, "eglMakeCurrent")) new_context();
    if (r->is_d3d) save_shader(r);
    if (want_err && f->name[0] == 'g' && f->name[1] == 'l' && strcmp(f->name, "glGetError")) check_error(f->name);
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
    " pushq %rcx\n pushq %rdx\n pushq %r8\n pushq %r9\n pushq %r10\n subq $112, %rsp\n"
    " movups %xmm0, 48(%rsp)\n movups %xmm1, 64(%rsp)\n movups %xmm2, 80(%rsp)\n movups %xmm3, 96(%rsp)\n"
    " movq %rcx, 32(%rsp)\n movq %rdx, %r9\n movq %r10, %rcx\n leaq 152(%rsp), %rdx\n leaq 160(%rsp), %r8\n call prof_enter\n"
    " leaq prof_exit_stub(%rip), %r11\n movq %r11, 152(%rsp)\n movq %rax, %r11\n"
    " movups 48(%rsp), %xmm0\n movups 64(%rsp), %xmm1\n movups 80(%rsp), %xmm2\n movups 96(%rsp), %xmm3\n"
    " addq $112, %rsp\n popq %r10\n popq %r9\n popq %r8\n popq %rdx\n popq %rcx\n jmp *%r11\n"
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
static void note(const char *n, void *r)
{
    if (!strcmp(n, "eglGetCurrentContext")) p_curctx = r;
    if (!strcmp(n, "glEnable")) p_enable = r;
    if (!strcmp(n, "glGetError")) p_geterror = r;
    if (!strcmp(n, "glGetIntegerv")) p_getint = r;
    if (!strcmp(n, "glDebugMessageCallbackKHR") || (!p_dbgcb && !strcmp(n, "glDebugMessageCallback"))) p_dbgcb = r;
    if (!strcmp(n, "glDebugMessageControlKHR")) p_dbgctl = r;
}
static FARPROC WINAPI my_egpa(const char *n) { FARPROC r = real_egpa(n); note(n, (void *)r); return (FARPROC)wrap((void *)r, n); }
static FARPROC WINAPI my_gpa(HMODULE m, LPCSTR n)
{
    FARPROC r = GetProcAddress(m, n);
    if (!r || !prof || (ULONG_PTR)n < 65536) return r;
    note(n, (void *)r);
    if (want_msgs && !p_dbgcb && !strncmp(n, "gl", 2)) {     /* the engine may never ask for these */
        note("glDebugMessageCallbackKHR", (void *)GetProcAddress(m, "glDebugMessageCallbackKHR"));
        note("glDebugMessageControlKHR", (void *)GetProcAddress(m, "glDebugMessageControlKHR"));
        note("glEnable", (void *)GetProcAddress(m, "glEnable"));
    }
    if (!strcmp(n, "D3DCompile")) p_disas = (disas_fn)(void *)GetProcAddress(m, "D3DDisassemble");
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
    report(40, "TOTAL");
    for (i = 0; i < nerrs; i++) fprintf(prof, "errors %ld x: %x after %s\n", errs[i].n, errs[i].e, errs[i].fn);
    for (i = 0; i < nmsgs; i++) fprintf(prof, "message %ld x: %.300s\n", msgs[i].n, msgs[i].text);
    fflush(prof); prof = NULL;
}
static void prof_start(void)
{
    const char *f = getenv("UWP_GLPROF");
    want_msgs = getenv("UWP_GLMSG") != NULL;
    if (getenv("UWP_SHADERS")) shader_from = atoi(getenv("UWP_SHADERS"));
    want_err = getenv("UWP_GLERR") != NULL;
    if (!f || !*f) return;
    QueryPerformanceFrequency(&qpf); QueryPerformanceCounter(&qpc0); InitializeCriticalSection(&prof_lock);
    code = VirtualAlloc(NULL, 3000 * 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    prof = fopen(f, "w"); (void)code_pos;
    if (prof) CreateThread(NULL, 0, reporter, NULL, 0, NULL);
}
static wchar_t dir[MAX_PATH];


/* ---- The app's part: takes the pictures every 16 ms like the app, keeps one every few seconds as a file, moves the mouse.
   UWP_SHOTS=<folder>  UWP_SHOT_EVERY=<seconds>  UWP_MOUSE=1  UWP_PANEL=1 (GPU direct, with a panel that only counts) */
typedef struct FakePanel { void **vt; } FakePanel;
static HRESULT WINAPI fp_qi(FakePanel *t, const void *iid, void **out) { (void)iid; *out = t; return S_OK; }
static ULONG WINAPI fp_ref(FakePanel *t) { (void)t; return 1; }
/* UWP_WINDOW=1: a real window (960x540) that shows the swap chain by DirectComposition, like the app's panel; pictures of it are kept too */
static HWND win;
static IUnknown *volatile win_sc;
#define VT(o, n) ((*(void ***)(o))[n])
static DWORD WINAPI window_thread(void *u)
{
    typedef HRESULT (WINAPI *cd_fn)(void *, UINT, HMODULE, UINT, const void *, UINT, UINT, void **, void *, void *);
    typedef HRESULT (WINAPI *dc_fn)(void *, const GUID *, void **);
    static const GUID iid_dxgi = {0x54ec77fa, 0x1377, 0x44e6, {0x8c, 0x32, 0x88, 0xfd, 0x5f, 0x44, 0xc8, 0x4c}};
    static const GUID iid_dc = {0xc37ea93a, 0xe7aa, 0x450d, {0xb1, 0x6f, 0x97, 0x46, 0xcb, 0x04, 0x07, 0xf3}};
    cd_fn cd = (cd_fn)(void *)GetProcAddress(LoadLibraryA("d3d11.dll"), "D3D11CreateDevice");
    dc_fn dc = (dc_fn)(void *)GetProcAddress(LoadLibraryA("dcomp.dll"), "DCompositionCreateDevice");
    void *dev = NULL, *dxgi = NULL, *comp = NULL, *target = NULL, *visual = NULL;
    HRESULT h[8] = { 0 };
    MSG m;
    int done = 0;
    (void)u;
    win = CreateWindowExA(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOPMOST, "STATIC", "test", WS_POPUP | WS_VISIBLE, 0, 0, 960, 540, NULL, NULL, NULL, NULL);
    h[0] = cd ? cd(NULL, 1, NULL, 0x20, NULL, 0, 7, &dev, NULL, NULL) : -1;
    if (FAILED(h[0]) && cd) h[0] = cd(NULL, 5, NULL, 0x20, NULL, 0, 7, &dev, NULL, NULL);
    if (dev) h[1] = ((HRESULT (WINAPI *)(void *, const GUID *, void **))VT(dev, 0))(dev, &iid_dxgi, &dxgi);
    if (dxgi && dc) h[2] = dc(dxgi, &iid_dc, &comp);
    if (comp) h[3] = ((HRESULT (WINAPI *)(void *, HWND, BOOL, void **))VT(comp, 6))(comp, win, TRUE, &target);
    if (comp) h[4] = ((HRESULT (WINAPI *)(void *, void **))VT(comp, 7))(comp, &visual);
    printf("window %p, d3d %lx, dxgi %lx, dcomp %lx, target %lx, visual %lx\n", (void *)win, h[0], h[1], h[2], h[3], h[4]); fflush(stdout);
    for (;;) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        if (win_sc && !done && target && visual) {
            h[5] = ((HRESULT (WINAPI *)(void *, void *))VT(visual, 15))(visual, win_sc);
            h[6] = ((HRESULT (WINAPI *)(void *, void *))VT(target, 3))(target, visual);
            h[7] = ((HRESULT (WINAPI *)(void *))VT(comp, 3))(comp);
            printf("window shows the swap chain: content %lx, root %lx, commit %lx\n", h[5], h[6], h[7]); fflush(stdout); done = 1;
        }
        Sleep(10);
    }
}
static void save_bmp(const char *name, const BYTE *px, int w, int h);
static void window_shot(const char *name)
{
    HDC s = GetDC(NULL), d = CreateCompatibleDC(s);
    BITMAPINFO i = { { sizeof(BITMAPINFOHEADER), 960, -540, 1, 32, BI_RGB } };
    void *px = NULL;
    HBITMAP b = CreateDIBSection(d, &i, DIB_RGB_COLORS, &px, NULL, 0);
    if (b && px) { SelectObject(d, b); BitBlt(d, 0, 0, 960, 540, s, 0, 0, SRCCOPY); GdiFlush(); save_bmp(name, px, 960, 540); DeleteObject(b); }
    DeleteDC(d); ReleaseDC(NULL, s);
}
static HRESULT WINAPI fp_set(FakePanel *t, IUnknown *sc) { (void)t; if (sc) sc->lpVtbl->AddRef(sc); win_sc = sc; printf("panel: swap chain attached\n"); fflush(stdout); return S_OK; }
static void *fp_vt[] = { (void *)fp_qi, (void *)fp_ref, (void *)fp_ref, (void *)fp_set };
static FakePanel fake_panel = { fp_vt };
static HMODULE engine;
static const char *shots;

static void save_bmp(const char *name, const BYTE *px, int w, int h)
{
    BITMAPFILEHEADER f = { 0x4d42 };
    BITMAPINFOHEADER i = { sizeof i, w, -h, 1, 32, BI_RGB };
    char path[MAX_PATH];
    FILE *o;
    f.bfOffBits = sizeof f + sizeof i; f.bfSize = f.bfOffBits + w * h * 4;
    snprintf(path, sizeof path, "%s/%s.bmp", shots, name);
    if ((o = fopen(path, "wb"))) { fwrite(&f, sizeof f, 1, o); fwrite(&i, sizeof i, 1, o); fwrite(px, w * 4, h, o); fclose(o); }
}

/* UWP_HEAP=1: what the heaps of this process hold, every 50 s: how much, and the sizes that take the most */
static DWORD WINAPI heap_thread(void *u)
{
    static struct { size_t size, sum; unsigned n; } c[600];
    DWORD start = GetTickCount();
    (void)u;
    for (;;) {
        HANDLE h[64]; DWORD nh;
        Sleep(50000);
        nh = GetProcessHeaps(64, h);
        for (DWORD i = 0; i < nh && i < 64; i++) {
            PROCESS_HEAP_ENTRY e; size_t busy = 0, unused = 0, committed = 0; unsigned n = 0; int nb = 0;
            memset(&e, 0, sizeof e); memset(c, 0, sizeof c);
            if (!HeapLock(h[i])) continue;
            while (HeapWalk(h[i], &e)) {
                if (e.wFlags & PROCESS_HEAP_REGION) committed += e.Region.dwCommittedSize;
                else if (e.wFlags & PROCESS_HEAP_ENTRY_BUSY) {
                    size_t z = e.cbData ? e.cbData : 1, step = 16; int k = 0;
                    while (step * 16 < z) step *= 2;
                    z = (z + step - 1) / step * step; busy += e.cbData; n++;
                    while (k < nb && c[k].size != z) k++;
                    if (k < 600) { if (k == nb) nb++; c[k].size = z; c[k].sum += e.cbData; c[k].n++; }
                } else if (!(e.wFlags & PROCESS_HEAP_UNCOMMITTED_RANGE)) unused += e.cbData;
            }
            HeapUnlock(h[i]);
            if (busy + unused < 1 << 20) continue;
            printf("heap: %.0f s, heap %lu%s: committed %.1f MB, in use %.1f MB in %u blocks, unused %.1f MB; most:", (GetTickCount() - start) / 1000.0, i, h[i] == GetProcessHeap() ? " (main)" : "", committed / 1048576.0, busy / 1048576.0, n, unused / 1048576.0);
            for (int t = 0; t < 22; t++) {
                int best = 0;
                for (int k = 1; k < nb; k++) if (c[k].sum > c[best].sum) best = k;
                if (!nb || !c[best].sum) break;
                printf(" %u x %.2f KB = %.1f,", c[best].n, c[best].size / 1024.0, c[best].sum / 1048576.0); c[best].sum = 0;
            }
            printf("\n"); fflush(stdout);
        }
    }
}

/* An English keyboard: the numbers of the keys of a PC */
static void type_text(void (*keyf)(int, int), const char *q)
{
    static const char low[] = "\0\0331234567890-=\b\tqwertyuiop[]\n\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ", up[] = "\0\033!@#$%^&*()_+\b\tQWERTYUIOP{}\n\0ASDFGHJKL:\"~\0|ZXCVBNM<>?\0*\0 ";
    for (; *q; q++) {
        int k, sh = 0;
        for (k = 1; k < (int)sizeof low - 1; k++) if (low[k] == *q) break;
        if (k == sizeof low - 1) { sh = 1; for (k = 1; k < (int)sizeof up - 1; k++) if (up[k] == *q) break; if (k == sizeof up - 1) continue; }
        if (sh) { keyf(42, 1); Sleep(30); }
        keyf(k, 1); Sleep(35); keyf(k, 0); Sleep(35);
        if (sh) { keyf(42, 0); Sleep(30); }
    }
}

static DWORD WINAPI app_thread(void *u)
{
    int (*get)(BYTE *, int, int *, int *, int *) = (void *)GetProcAddress(engine, "qemu_dll_get_frame");
    int (*attach)(void) = (void *)GetProcAddress(engine, "qemu_dll_attach_panel");
    int (*info)(int *, int *) = (void *)GetProcAddress(engine, "qemu_dll_direct_info");
    void (*snap)(void) = (void *)GetProcAddress(engine, "qemu_dll_request_snapshot");
    void (*absm)(int, int, int, int) = (void *)GetProcAddress(engine, "qemu_dll_abs");
    static BYTE buf[2560 * 1600 * 4];
    void (*keyf)(int, int) = (void *)GetProcAddress(engine, "qemu_dll_key");
    /* A hand on the mouse, and the arrow of the Xbox.  The file auto.txt (the guest can write it) has two numbers: the mouse changes by
       itself like in the app (1) or is always the normal one (0); the hand moves to and fro all the time (1), a little every 20 s (2), not (0) */
    void (*mousef)(int, int, int, int) = (void *)GetProcAddress(engine, "qemu_dll_mouse");
    int (*wish)(int) = (void *)GetProcAddress(engine, "qemu_dll_mouse_wish"), (*ptr)(int *, int *, int *) = (void *)GetProcAddress(engine, "qemu_dll_pointer");
    int (*ptrimg)(BYTE *, int, int *, int *, int *, int *) = (void *)GetProcAddress(engine, "qemu_dll_pointer_image");
    int automode = 0, hand = 0, rel = 0, btn = 0, ptr_was = 0, ptr_shape = 0; double ax = 640, ay = 360; DWORD auto_at = 0; FILE *mlog = fopen("mouselog.txt", "w"); if (!mlog) mlog = stdout;
    /* UWP_SCRIPT=<file>: lines "seconds abs x y buttons" (0..32767), "seconds click x y" (pixels of 1280 x 720), "seconds key number", "seconds shot name" */
    static struct { double t; char what[12]; int a, b, c; char n[40], line[200]; } sc[400]; int nsc = 0, isc = 0;
    if (getenv("UWP_SCRIPT")) { FILE *f = fopen(getenv("UWP_SCRIPT"), "r"); char l[200]; while (f && nsc < 400 && fgets(l, sizeof l, f)) { char x[3][40] = { "", "", "" }; if (sscanf(l, "%lf %11s %39s %39s %39s", &sc[nsc].t, sc[nsc].what, x[0], x[1], x[2]) >= 3) { sc[nsc].a = atoi(x[0]); sc[nsc].b = atoi(x[1]); sc[nsc].c = atoi(x[2]); strcpy(sc[nsc].n, x[0]); { char *q = strstr(l, sc[nsc].what) + strlen(sc[nsc].what) + 1; snprintf(sc[nsc].line, 200, "%s", q); sc[nsc].line[strcspn(sc[nsc].line, "\r\n")] = 0; } nsc++; } } if (f) fclose(f); }
    int every = getenv("UWP_SHOT_EVERY") ? atoi(getenv("UWP_SHOT_EVERY")) : 20, panel = getenv("UWP_PANEL") != NULL, mouse = getenv("UWP_MOUSE") != NULL;
    int w = 0, h = 0, seq = -1, n = 0, attached = 0, frames = 0, asked = 0, last_frames = 0, last_direct = 0;
    DWORD t0 = GetTickCount(), next = every * 1000, tick = 0, rep = 10000;
    char name[40];
    (void)u;
    for (;; tick++) {
        DWORD t = GetTickCount() - t0;
        int dw = 0, dh = 0, d = info ? info(&dw, &dh) : 0;
        Sleep(16);
        if (panel && !attached && attach) attached = attach() == 1;
        if (get && get(buf, sizeof buf, &w, &h, &seq)) frames++;
        while (isc < nsc && t >= sc[isc].t * 1000) {
            if (!strcmp(sc[isc].what, "abs") && absm) absm(sc[isc].a, sc[isc].b, 0, sc[isc].c);
            else if ((!strcmp(sc[isc].what, "click") || !strcmp(sc[isc].what, "double")) && absm) { int x = sc[isc].a * 32767 / 1280, y = sc[isc].b * 32767 / 720; absm(x, y, 0, 0); Sleep(300); for (int k = 0; k < (sc[isc].what[0] == 'd' ? 2 : 1); k++) { absm(x, y, 0, 1); Sleep(90); absm(x, y, 0, 0); Sleep(110); } }
            else if (!strcmp(sc[isc].what, "key") && keyf) { keyf(sc[isc].a, 1); Sleep(60); keyf(sc[isc].a, 0); }
            else if (!strcmp(sc[isc].what, "down") && keyf) keyf(sc[isc].a, 1);
            else if (!strcmp(sc[isc].what, "up") && keyf) keyf(sc[isc].a, 0);
            else if (!strcmp(sc[isc].what, "type") && keyf) type_text(keyf, sc[isc].line);
            else if (!strcmp(sc[isc].what, "shot")) {
                int x = 0, y = 0, sh = 0, pw, ph, hx, hy; static BYTE pic[256 * 256 * 4];
                if (panel && d && snap) snap();
                Sleep(600); if (get) get(buf, sizeof buf, &w, &h, &seq);
                if (w > 0 && ptr && ptr(&x, &y, &sh) == 1 && ptrimg && ptrimg(pic, sizeof pic, &pw, &ph, &hx, &hy)) {      /* the pointer as the app draws it */
                    for (int j = 0; j < ph; j++) for (int i = 0; i < pw; i++) {
                        int X = x - hx + i, Y = y - hy + j; BYTE *q = pic + (j * pw + i) * 4, *o = buf + (Y * w + X) * 4;
                        if (X >= 0 && Y >= 0 && X < w && Y < h) for (int k = 0; k < 3; k++) { int v = q[k] + o[k] * (255 - q[3]) / 255; o[k] = v > 255 ? 255 : v; }
                    }
                    fprintf(mlog, "pointer picture %d: %dx%d, tip %d,%d, at %d,%d\n", sh, pw, ph, hx, hy, x, y); fflush(mlog);
                }
                if (w > 0) save_bmp(sc[isc].n, buf, w, h);
            }
            else if (!strcmp(sc[isc].what, "hand")) { FILE *f = fopen("auto.txt", "w"); if (f) { fprintf(f, "%d %d", sc[isc].a, sc[isc].b); fclose(f); } }
            printf("script %.1f %s %s\n", t / 1000.0, sc[isc].what, sc[isc].n); fflush(stdout); isc++;
        }
        if (t >= auto_at) {
            FILE *f = fopen("auto.txt", "r"); int a = automode, b = hand;
            if (f) { if (fscanf(f, "%d %d", &a, &b) == 2 && (a != automode || b != hand)) { fprintf(mlog, "mouse %.1f: changes by itself %d, hand %d\n", t / 1000.0, a, b); fflush(mlog); } fclose(f); }
            automode = a; hand = b; auto_at = t + 500;
        }
        if (ptr) {
            int x = 0, y = 0, sh = 0, st = ptr(&x, &y, &sh);
            if (st != ptr_was || (sh != ptr_shape && sh < 40)) { fprintf(mlog, "mouse %.2f: pointer of Linux %s at %d,%d, picture %d\n", t / 1000.0, st == 1 ? "shown" : st == 2 ? "hidden" : "none", x, y, sh); fflush(mlog); }
            ptr_was = st; ptr_shape = sh;
            if (wish && rel != (automode ? wish(rel) : 0)) {
                rel = !rel; if (!rel && st == 1) { ax = x; ay = y; }
                fprintf(mlog, "mouse %.2f: now %s\n", t / 1000.0, rel ? "FOR GAMES" : "NORMAL"); fflush(mlog);
            }
        }
        if (hand == 3 && absm && mousef) {
            /* like in a fight: the mouse moves all the time, 600 pixels to the right and back, and the button goes down and up meanwhile */
            static DWORD last3; static int k; int steps = (t - last3) / 16; if (steps > 6) steps = 6;
            if (steps) {
                int dx = 0, b = t / 400 & 1; last3 = t;
                for (int i = 0; i < steps; i++, k++) dx += k / 60 % 2 ? -10 : 10;
                btn = b; ax += dx; if (ax < 0) ax = 0; if (ax > 1279) ax = 1279;
                if (rel) mousef(dx, 0, 0, btn); else absm((int)(ax * 32767 / 1279), (int)(ay * 32767 / 719), 0, btn);
            }
        }
        if (hand && hand < 3 && absm && mousef) {
            /* one and a half seconds: 480 pixels to the right, a click, 480 back */
            static DWORD last, cycle; static int moved; DWORD c = t % 1500; int dx = 0, b = c >= 560 && c < 640, act = hand == 1 || (hand == 2 && t % 21000 < 3000);
            int steps = (t - last) / 16; if (steps > 6) steps = 6; if (steps) last = t;
            if (t / 1500 != cycle && !moved) cycle = t / 1500;
            if (act && t / 1500 == cycle && c < 700 && moved < 480) dx = moved + 24 * steps > 480 ? 480 - moved : 24 * steps;
            else if (moved > 0 && (c >= 750 || t / 1500 != cycle)) dx = moved - 24 * steps < 0 ? -moved : -24 * steps;
            moved += dx;
            if (hand != 1) b = 0;
            if (dx || b != btn) {
                btn = b; ax += dx; if (ax < 0) ax = 0; if (ax > 1279) ax = 1279;
                if (rel) mousef(dx, 0, 0, btn); else absm((int)(ax * 32767 / 1279), (int)(ay * 32767 / 719), 0, btn);
            }
        }
        if (mouse && absm && t % 10000 < 2500 && tick % 3 == 0) absm(9000 + (t % 2500) * 6, 12000 + (t % 1250) * 8, 0, 0);
        if (t >= next - 400 && !asked && panel && d && snap) { snap(); asked = 1; }
        if (t >= next) {
            snprintf(name, sizeof name, "host-%03d", (int)(next / 1000)); if (w > 0) save_bmp(name, buf, w, h);
            if (win) { snprintf(name, sizeof name, "screen-%03d", (int)(next / 1000)); window_shot(name); }
            next += every * 1000; asked = 0; n++;
        }
        if (t >= rep) {
            if (prof) { EnterCriticalSection(&prof_lock); fprintf(prof, "%8.2f app: %d pictures by the normal way, %d direct (%dx%d)\n", now_s(), frames - last_frames, d - last_direct, dw, dh); fflush(prof); LeaveCriticalSection(&prof_lock); }
            last_frames = frames; last_direct = d; rep += 10000;
            if (rep % 60000 == 0) memory_peak();
        }
    }
}

static void app_start(HMODULE h)
{
    void (*set)(void *) = (void *)GetProcAddress(h, "qemu_dll_set_panel");
    void (*size)(int, int, float, float) = (void *)GetProcAddress(h, "qemu_dll_set_panel_size");
    engine = h; shots = getenv("UWP_SHOTS");
    if (!shots || !*shots) return;
    if (getenv("UWP_PANEL") && set && size) {
        if (getenv("UWP_WINDOW")) { CreateThread(NULL, 0, window_thread, NULL, 0, NULL); size(960, 540, 1, 1); } else size(1920, 1080, 2, 2);
        set(&fake_panel);
    }
    CreateThread(NULL, 0, app_thread, NULL, 0, NULL);
}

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
    if (h && prof) {     /* the shader compiler is an import of its own there */
        HMODULE c = GetModuleHandleW(L"d3dcompiler_47.dll");
        void *f = c ? (void *)GetProcAddress(c, "D3DCompile") : NULL;
        if (f) { p_disas = (disas_fn)(void *)GetProcAddress(c, "D3DDisassemble"); printf("measuring: shader compiler, %d\n", replace_import(h, "D3DCompile", wrap(f, "D3DCompile"))); }
    }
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

/* An error that nobody has taken care of (the engine's own ones on purpose are caught before): where, and what has called it. broken.txt */
static LONG CALLBACK broken(EXCEPTION_POINTERS *e)
{
    static volatile LONG times; EXCEPTION_RECORD *r = e->ExceptionRecord; CONTEXT *c = e->ContextRecord; if (r->ExceptionCode >> 28 != 0xc || InterlockedIncrement(&times) > 3) return EXCEPTION_CONTINUE_SEARCH;
    FILE *f = fopen("broken.txt", "a"); if (!f) return EXCEPTION_CONTINUE_SEARCH;
    fprintf(f, "BROKEN: thread %lu, %08lx at %p, %s %p; rax %llx rcx %llx rdx %llx rbx %llx rsp %llx rbp %llx rsi %llx rdi %llx r8 %llx r9 %llx\n", GetCurrentThreadId(), r->ExceptionCode, r->ExceptionAddress, r->NumberParameters > 1 && r->ExceptionInformation[0] ? "writes to" : "reads from", r->NumberParameters > 1 ? (void *)r->ExceptionInformation[1] : NULL,
            c->Rax, c->Rcx, c->Rdx, c->Rbx, c->Rsp, c->Rbp, c->Rsi, c->Rdi, c->R8, c->R9);
    void **s = (void **)c->Rsp; int k = 0; for (int i = -1; i < 6000 && k < 60; i++) {
        void *a = i < 0 ? r->ExceptionAddress : NULL; HMODULE m; char n[MAX_PATH] = ""; if (i >= 0) { if ((char *)(s + i + 1) > (char *)((NT_TIB *)NtCurrentTeb())->StackBase) break; a = s[i]; }
        if ((ULONG_PTR)a < 0x10000 || !GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)a, &m)) continue; MEMORY_BASIC_INFORMATION b; if (!VirtualQuery(a, &b, sizeof b) || !(b.Protect & 0xf0)) continue;
        GetModuleFileNameA(m, n, MAX_PATH); char *l = strrchr(n, '\\'); fprintf(f, "BROKEN  %s %s+%llx\n", i < 0 ? "at" : "  ", l ? l + 1 : n, (unsigned long long)((char *)a - (char *)m)); k++;
    }
    fclose(f); return EXCEPTION_CONTINUE_SEARCH;
}
int main(int argc, char **argv)
{
    AddVectoredExceptionHandler(0, broken);
    HMODULE h;
    qemu_main_fn f;
    DWORD t0;
    int rc;
    wchar_t *s;

    if (argc < 4) { printf("usage: gpu_runner engine.dll out.txt qemu-system-x86_64 args...\n"); return 2; }
    limit_memory();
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
    if (h) CreateThread(NULL, 0, memory_teller, h, 0, NULL);
    if (!f) { printf("qemu_dll_main not found\n"); return 4; }
    app_start(h);
    fflush(stdout);
    t0 = GetTickCount();
    if (getenv("UWP_HEAP")) CreateThread(NULL, 0, heap_thread, NULL, 0, NULL);
    rc = f(argv[2], argc - 3, argv + 3);
    prof_total();
    memory_peak();
    printf("qemu_dll_main returned %d after %.1f s\n", rc, (GetTickCount() - t0) / 1000.0);
    fflush(stdout);
    return rc;
}
