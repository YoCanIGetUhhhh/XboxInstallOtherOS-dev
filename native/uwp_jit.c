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
