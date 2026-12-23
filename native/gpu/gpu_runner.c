/* Runs an engine DLL from the app's package on the build machine, for a test of the GPU mode.
   In the app the engine loads ANGLE with LoadPackagedLibrary, which only works inside an app package. So this program
   replaces that one import of the DLL by a function that loads the file from this program's own folder.
   Usage: gpu_runner <engine dll> <output text file> qemu-system-x86_64 <args...> */
#include <windows.h>
#include <stdio.h>
#include <string.h>

typedef int (*qemu_main_fn)(const char *, int, char **);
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
    f = (qemu_main_fn)GetProcAddress(h, "qemu_dll_main");
    if (!f) { printf("qemu_dll_main not found\n"); return 4; }
    fflush(stdout);
    t0 = GetTickCount();
    rc = f(argv[2], argc - 3, argv + 3);
    printf("qemu_dll_main returned %d after %.1f s\n", rc, (GetTickCount() - t0) / 1000.0);
    fflush(stdout);
    return rc;
}
