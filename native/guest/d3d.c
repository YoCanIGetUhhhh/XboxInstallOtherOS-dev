/* d3d.c : d3d9.dll and d3d8.dll for games in Proton, one file for both.

   Proton puts DXVK's d3d9.dll and d3d8.dll into the folder of a game. They need Vulkan, and Linux in this virtual PC only has a Vulkan
   that the processor draws. The engine gives Proton's script this file when it copies DXVK's (see native/uwp_files.c). DXVK stays for
   Direct3D 10 and 11. This file loads the best one that there is:
   1. Direct3D 9: the library of the app that hands all drawing straight to the graphics card (native/x3d). The app gives it out itself.
   2. Wine's own d3d9.dll or d3d8.dll, which draws with OpenGL, so also with the graphics card, but with much more work for the processor.

   Wine's own library cannot be loaded by its name here: Proton tells Wine to refuse it. A copy of it with another name is not refused.
   No C library, only kernel32: see build.sh. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "../x3d/proto.h"

static HMODULE self, real;
static const char *what;

#define NAMES \
    N(0, "Direct3DCreate9") N(1, "Direct3DCreate9Ex") N(2, "Direct3DShaderValidatorCreate9") N(3, "PSGPError") N(4, "PSGPSampleTexture") \
    N(5, "D3DPERF_BeginEvent") N(6, "D3DPERF_EndEvent") N(7, "D3DPERF_GetStatus") N(8, "D3DPERF_QueryRepeatFrame") N(9, "D3DPERF_SetMarker") \
    N(10, "D3DPERF_SetOptions") N(11, "D3DPERF_SetRegion") N(12, "DebugSetLevel") N(13, "DebugSetMute") N(14, "Direct3DCreate9On12") \
    N(15, "Direct3DCreate9On12Ex") N(16, "Direct3DCreate8") N(17, "ValidatePixelShader") N(18, "ValidateVertexShader") N(19, "D3D8GetSWInfo") \
    N(20, "Direct3D9EnableMaximizedWindowedModeShim")
#define COUNT 21
static const char *const names[COUNT] = {
#define N(i, n) n,
    NAMES
#undef N
};
FARPROC table[COUNT];

static WCHAR *add(WCHAR *to, const WCHAR *s) { while (*s) *to++ = *s++; *to = 0; return to; }

/* A call to the app: see native/x3d/proto.h. Elsewhere this instruction changes nothing in c. */
static void app(unsigned call, X3DCall *c)
{
    unsigned a = X3D_LEAF, b = 0; UINT_PTR d = (UINT_PTR)c;
    __asm__ volatile("cpuid" : "+a"(a), "+b"(b), "+c"(call), "+d"(d) : : "memory", "cc");
}
static void zero(void *p, SIZE_T n) { volatile char *c = p; while (n--) *c++ = 0; }

/* The library of the app into a file, because only the system can load it as it should be */
static HMODULE from_app(const WCHAR *to, unsigned number)
{
    X3DCall c; char *all, *old; DWORD size, at, n; HANDLE f; BOOL same = FALSE; zero(&c, sizeof c); c.id = number; app(X3D_FILE, &c); size = c.result[0];
    if (!size || size > 16 << 20 || !(all = VirtualAlloc(NULL, size, MEM_COMMIT, PAGE_READWRITE))) return NULL;
    for (at = 0; at < size; at += c.result[1]) { c.row = at; c.rows = 65536; c.data = (UINT_PTR)(all + at); c.result[1] = 0; app(X3D_FILE, &c); if (!c.result[1]) return NULL; }
    /* Another program of this game may use it already: then it must stay as it is */
    f = CreateFileW(to, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        if (GetFileSize(f, NULL) == size && (old = VirtualAlloc(NULL, size, MEM_COMMIT, PAGE_READWRITE)) != NULL) {
            if (ReadFile(f, old, size, &n, NULL) && n == size) for (same = TRUE, at = 0; same && at < size; at++) same = old[at] == all[at];
            VirtualFree(old, 0, MEM_RELEASE);
        }
        CloseHandle(f);
    }
    if (!same) {
        f = CreateFileW(to, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, 0, NULL); if (f == INVALID_HANDLE_VALUE) return NULL;
        same = WriteFile(f, all, size, &n, NULL) && n == size; CloseHandle(f);
    }
    VirtualFree(all, 0, MEM_RELEASE); return same ? LoadLibraryExW(to, NULL, LOAD_WITH_ALTERED_SEARCH_PATH) : NULL;
}

static void load(void)
{
    static WCHAR dir[2048], from[4096], to[2048]; WCHAR me[300], var[16], *name, *p; int i, k; DWORD n = GetModuleFileNameW(self, me, 299); me[n < 299 ? n : 299] = 0;
    for (name = p = me; *p; p++) if (*p == '\\' || *p == '/') name = p + 1;
    if (!(n = GetTempPathW(1024, to)) || n >= 1024) return;
    if (name[0] && name[1] && name[2] && name[3] == '9' && !GetEnvironmentVariableW(L"XBOX_VM_OPENGL", var, 16)) {
        add(to + n, sizeof(void *) == 8 ? L"xbox-vm-direct64-d3d9.dll" : L"xbox-vm-direct32-d3d9.dll");
        real = from_app(to, sizeof(void *) == 8 ? X3D_F_D3D9_64 : X3D_F_D3D9_32); if (real) { what = "xbox-vm: Direct3D 9 is drawn straight by the graphics card\n"; OutputDebugStringA(what); return; }
    }
    p = add(add(to + n, sizeof(void *) == 8 ? L"xbox-vm-wine64-" : L"xbox-vm-wine32-"), name);
    for (i = 0; i < 8 && !real; i++) {
        /* Wine keeps the folders of its own libraries in these variables, as \??\Z:\... or \??\unix\... */
        add(var, L"WINEDLLDIR0"); var[10] = '0' + i; n = GetEnvironmentVariableW(var, dir, 2048); if (!n || n >= 2048) break;
        if (dir[0] == '\\' && dir[1] == '?') dir[1] = '\\', dir[2] = '?';
        for (k = 0; k < 2 && !real; k++) {
            p = add(from, dir); if (!k) p = add(p, sizeof(void *) == 8 ? L"\\x86_64-windows" : L"\\i386-windows"); add(add(p, L"\\"), name);
            if (GetFileAttributesW(from) == INVALID_FILE_ATTRIBUTES) continue;
            for (n = 0; n < 5; n++) {
                /* If Wine itself opens this name, it gets the file that you read: so the app is told that it must be Wine's own one this time.
                   The copy fails if another program of this game uses it already: then it is the right file. */
                X3DCall c; WIN32_FILE_ATTRIBUTE_DATA a; app(X3D_OWN, &c); if (!CopyFileW(from, to, FALSE)) break;
                if (!GetFileAttributesExW(to, GetFileExInfoStandard, &a) || a.nFileSizeHigh || a.nFileSizeLow > 65536) break;
            }
            real = LoadLibraryExW(to, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
        }
    }
    OutputDebugStringA(real ? "xbox-vm: Wine's own Direct3D is used, which draws with the graphics card\n" : "xbox-vm: Wine's own Direct3D could not be loaded\n");
}
static BOOL CALLBACK once(INIT_ONCE *o, void *a, void **b) { load(); return TRUE; }
static UINT_PTR WINAPI nothing(void) { return 0; }

/* The first call of a function: finds the real one */
FARPROC __cdecl find(unsigned i)
{
    static INIT_ONCE o; FARPROC f; InitOnceExecuteOnce(&o, once, NULL, NULL);
    f = real ? GetProcAddress(real, names[i]) : NULL; if (!f) f = (FARPROC)nothing;
    return table[i] = f;
}

#ifdef __x86_64__
#define N(i, n) ".globl t" #i "\nt" #i ": movl $" #i ", %eax\n jmp go\n"
__asm__(".text\n" NAMES
    "go: leaq table(%rip), %r11\n movq (%r11,%rax,8), %r11\n testq %r11, %r11\n je 1f\n jmp *%r11\n"
    "1: pushq %rcx\n pushq %rdx\n pushq %r8\n pushq %r9\n subq $40, %rsp\n movl %eax, %ecx\n call find\n addq $40, %rsp\n popq %r9\n popq %r8\n popq %rdx\n popq %rcx\n jmp *%rax\n");
#else
#define N(i, n) ".globl _t" #i "\n_t" #i ": movl $" #i ", %eax\n jmp go\n"
__asm__(".text\n" NAMES
    "go: pushl %ecx\n movl _table(,%eax,4), %ecx\n testl %ecx, %ecx\n je 1f\n movl %ecx, %eax\n popl %ecx\n jmp *%eax\n"
    "1: pushl %edx\n pushl %eax\n call _find\n addl $4, %esp\n popl %edx\n popl %ecx\n jmp *%eax\n");
#endif
#undef N

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, void *x)
{
    if (why == DLL_PROCESS_ATTACH) { self = h; DisableThreadLibraryCalls(h); }
    return TRUE;
}
