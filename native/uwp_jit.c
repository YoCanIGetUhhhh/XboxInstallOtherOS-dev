/* Memory for QEMU's code generator (the JIT buffer), done the way UWP/Xbox apps are allowed to.
   QEMU normally calls VirtualAlloc(... PAGE_EXECUTE_READWRITE), which an Xbox app may not do.
   Here we ask for read/write memory first, then switch it to read+write+execute.
   No windows.h on purpose (it would declare the blocked versions). */
#include <stdio.h>
#include <stddef.h>

__declspec(dllimport) void *__stdcall VirtualAllocFromApp(void *, size_t, unsigned long, unsigned long);
__declspec(dllimport) int __stdcall VirtualProtectFromApp(void *, size_t, unsigned long, unsigned long *);
__declspec(dllimport) unsigned long __stdcall GetLastError(void);
__declspec(dllimport) void __stdcall SetLastError(unsigned long);

#define MEM_COMMIT_RESERVE 0x3000
#define PAGE_READWRITE 0x04
#define PAGE_EXECUTE_READWRITE 0x40

void *uwp_jit_alloc(size_t size)
{
    unsigned long old = 0, err;
    void *p = VirtualAllocFromApp(NULL, size, MEM_COMMIT_RESERVE, PAGE_READWRITE);
    if (!p) {
        err = GetLastError();
        fprintf(stderr, "uwp_jit: VirtualAllocFromApp(%zu bytes) failed, error %lu\n", size, err);
        SetLastError(err);
        return NULL;
    }
    if (!VirtualProtectFromApp(p, size, PAGE_EXECUTE_READWRITE, &old)) {
        err = GetLastError();
        fprintf(stderr, "uwp_jit: making the %zu byte code buffer read+write+execute failed, error %lu\n", size, err);
        SetLastError(err);
        return NULL;
    }
    fprintf(stderr, "uwp_jit: code buffer of %zu bytes is ready (read+write+execute)\n", size);
    return p;
}

/* ---- Memory test (Settings > Memory test) ------------------------------------------------------------------
   Maps a big file from the app's storage into memory and touches it page by page, so the app can compare
   "app memory used" before and after. Only calls an Xbox app is allowed to make (CreateFile2,
   CreateFileMappingFromApp, MapViewOfFileFromApp). Three steps from C#: map, touch (in slices), close. */
__declspec(dllimport) void *__stdcall CreateFile2(const unsigned short *, unsigned long, unsigned long, unsigned long, void *);
__declspec(dllimport) void *__stdcall CreateFileMappingFromApp(void *, void *, unsigned long, unsigned long long, const unsigned short *);
__declspec(dllimport) void *__stdcall MapViewOfFileFromApp(void *, unsigned long, unsigned long long, size_t);
__declspec(dllimport) int __stdcall UnmapViewOfFile(const void *);
__declspec(dllimport) int __stdcall CloseHandle(void *);

static void *mt_file = (void *)-1;
static void *mt_map = NULL;
static unsigned long mt_err = 0;

__declspec(dllexport) unsigned long qemu_dll_memtest_error(void) { return mt_err; }

/* Returns the start of the mapped view, or NULL (then qemu_dll_memtest_error() says why). */
__declspec(dllexport) void *qemu_dll_memtest_map(const unsigned short *path, unsigned long long bytes)
{
    void *view;
    mt_err = 0;
    mt_file = CreateFile2(path, 0xC0000000 /* read+write */, 0, 3 /* OPEN_EXISTING */, NULL);
    if (mt_file == (void *)-1) { mt_err = GetLastError(); mt_file = (void *)-1; return NULL; }
    mt_map = CreateFileMappingFromApp(mt_file, NULL, 0x04 /* PAGE_READWRITE */, bytes, NULL);
    if (!mt_map) { mt_err = GetLastError(); CloseHandle(mt_file); mt_file = (void *)-1; return NULL; }
    view = MapViewOfFileFromApp(mt_map, 0x02 /* FILE_MAP_WRITE */, 0, (size_t)bytes);
    if (!view) { mt_err = GetLastError(); CloseHandle(mt_map); CloseHandle(mt_file); mt_map = NULL; mt_file = (void *)-1; return NULL; }
    return view;
}

/* Writes one byte in every 4 KB page from from_mb to to_mb, so Windows really has to back them. */
__declspec(dllexport) void qemu_dll_memtest_touch(void *base, unsigned long long from_mb, unsigned long long to_mb)
{
    volatile unsigned char *p = (volatile unsigned char *)base;
    unsigned long long off = from_mb << 20, end = to_mb << 20;
    for (; off < end; off += 4096) {
        p[off] = (unsigned char)(off >> 12);
    }
}

__declspec(dllexport) void qemu_dll_memtest_close(void *base)
{
    if (base) UnmapViewOfFile(base);
    if (mt_map) CloseHandle(mt_map);
    if (mt_file != (void *)-1) CloseHandle(mt_file);
    mt_map = NULL;
    mt_file = (void *)-1;
}

/* ---- Crash logger (Settings > Capture everything) ---------------------------------------------------------
   Writes a line to a text file the moment something fatal happens inside the app (bad memory access, illegal
   instruction, stack overflow, abort), before Windows closes it. Looks at the problem only; it never changes
   what happens next (the handler returns "keep looking"). Calls used: AddVectoredExceptionHandler, CreateFile2,
   WriteFile, GetCurrentThreadId, GetTickCount64 - all allowed in an Xbox app. */
#include <signal.h>
#include <string.h>
extern char __ImageBase;
__declspec(dllimport) void *__stdcall AddVectoredExceptionHandler(unsigned long, long (__stdcall *)(void *));
__declspec(dllimport) int __stdcall WriteFile(void *, const void *, unsigned long, unsigned long *, void *);
__declspec(dllimport) unsigned long __stdcall GetCurrentThreadId(void);
__declspec(dllimport) unsigned long long __stdcall GetTickCount64(void);

static void *cl_file = (void *)-1;
static int cl_count = 0;

static void cl_write(const char *s)
{
    unsigned long n = 0;
    if (cl_file != (void *)-1) WriteFile(cl_file, s, (unsigned long)strlen(s), &n, NULL);
}

static long __stdcall cl_handler(void *info)
{
    struct rec { unsigned long code, flags; struct rec *next; void *addr; unsigned long nparams; unsigned long long p[15]; };
    struct rec *r = *(struct rec **)info;
    char buf[400];
    unsigned long c = r->code;
    if (c != 0xC0000005UL && c != 0xC000001DUL && c != 0xC0000094UL && c != 0xC00000FDUL && c != 0xC0000374UL &&
        c != 0xC0000096UL && c != 0xC000008CUL && c != 0x80000003UL && c != 0xC0000025UL && c != 0xC0000420UL)
        return 0;   /* ordinary exceptions many programs use on purpose: ignore */
    if (cl_count++ >= 40) return 0;
    snprintf(buf, sizeof buf, "[crash logger] +%llu ms  thread %lu  exception 0x%08lX at %p (qemu.dll+0x%llX)",
             GetTickCount64(), GetCurrentThreadId(), c, r->addr,
             (unsigned long long)((char *)r->addr - &__ImageBase));
    cl_write(buf);
    if (c == 0xC0000005UL && r->nparams >= 2)
        snprintf(buf, sizeof buf, "  %s address 0x%llX", r->p[0] == 0 ? "read of" : (r->p[0] == 1 ? "write to" : "execute at"), r->p[1]);
    else buf[0] = 0;
    cl_write(buf);
    cl_write("\r\n");
    return 0;   /* EXCEPTION_CONTINUE_SEARCH */
}

static void cl_abort(int sig)
{
    char buf[120];
    snprintf(buf, sizeof buf, "[crash logger] +%llu ms  thread %lu  signal %d (abort or illegal operation in the C runtime)\r\n",
             GetTickCount64(), GetCurrentThreadId(), sig);
    cl_write(buf);
}

/* Returns 1 when the logger is on. Safe to call more than once. */
__declspec(dllexport) int qemu_dll_crashlog_install(const unsigned short *path)
{
    if (cl_file != (void *)-1) return 1;
    cl_file = CreateFile2(path, 0x00100004 /* SYNCHRONIZE + append data */, 3 /* share read+write */, 4 /* OPEN_ALWAYS */, NULL);
    if (cl_file == (void *)-1) return 0;
    AddVectoredExceptionHandler(1, cl_handler);
    signal(SIGABRT, cl_abort);
    cl_write("[crash logger] on\r\n");
    return 1;
}
