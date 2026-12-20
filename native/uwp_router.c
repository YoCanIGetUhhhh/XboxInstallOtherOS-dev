/* qemu.dll "router": the package carries two engines, qemu_normal.dll and qemu_pgo.dll (built with profile-guided
   optimisation). The app talks to qemu.dll as always; on the first call this file loads the engine chosen in
   Settings (UWP_ENGINE=pgo or normal, set by the app before its first call) and passes every call on to it.
   No windows.h on purpose: only calls an Xbox app may use (LoadPackagedLibrary, GetProcAddress, GetEnvironmentVariableW). */
typedef unsigned short wchar16;
__declspec(dllimport) void *__stdcall LoadPackagedLibrary(const wchar16 *, unsigned long);
__declspec(dllimport) void *__stdcall GetProcAddress(void *, const char *);
__declspec(dllimport) unsigned long __stdcall GetEnvironmentVariableW(const wchar16 *, wchar16 *, unsigned long);

static void *eng;
static const char *eng_name = "not loaded yet";

static void *load(void)
{
    wchar16 v[16];
    if (eng) return eng;
    unsigned long n = GetEnvironmentVariableW((const wchar16 *)L"UWP_ENGINE", v, 16);
    int want_pgo = n == 3 && v[0] == 'p' && v[1] == 'g' && v[2] == 'o';
    if (want_pgo) {
        eng = LoadPackagedLibrary((const wchar16 *)L"qemu_pgo.dll", 0);
        if (eng) { eng_name = "PGO (profile-guided)"; return eng; }
    }
    eng = LoadPackagedLibrary((const wchar16 *)L"qemu_normal.dll", 0);
    eng_name = eng ? (want_pgo ? "normal (PGO engine failed to load)" : "normal") : "NONE (engine failed to load)";
    return eng;
}

#define FWD(ret, name, params, args)                                         \
    __declspec(dllexport) ret name params                                    \
    {                                                                        \
        static ret (*f) params;                                              \
        if (!f) { void *e = load(); if (e) f = (ret (*) params)GetProcAddress(e, #name); } \
        return f ? f args : (ret)0;                                          \
    }
#define FWDV(name, params, args)                                             \
    __declspec(dllexport) void name params                                   \
    {                                                                        \
        static void (*f) params;                                             \
        if (!f) { void *e = load(); if (e) f = (void (*) params)GetProcAddress(e, #name); } \
        if (f) f args;                                                       \
    }

FWD(int, qemu_dll_ping, (void), ())
FWDV(qemu_dll_set_panel, (void *p), (p))
FWDV(qemu_dll_request_snapshot, (void), ())
FWD(int, qemu_dll_direct_info, (int *w, int *h), (w, h))
FWDV(qemu_dll_stop, (void), ())
FWD(int, qemu_dll_main, (const char *o, int c, char **v), (o, c, v))
FWD(int, qemu_dll_hmp, (const char *c, char *o, int cap, int t), (c, o, cap, t))
FWDV(qemu_dll_set_panel_size, (int w, int h, float sx, float sy), (w, h, sx, sy))
FWD(int, qemu_dll_attach_panel, (void), ())
FWD(int, qemu_dll_get_frame, (unsigned char *d, int cap, int *w, int *h, int *seq), (d, cap, w, h, seq))
FWDV(qemu_dll_key, (int k, int d), (k, d))
FWDV(qemu_dll_mouse, (int dx, int dy, int wh, int b), (dx, dy, wh, b))
FWDV(qemu_dll_abs, (int x, int y, int wh, int b), (x, y, wh, b))
FWD(unsigned long, qemu_dll_memtest_error, (void), ())
FWD(void *, qemu_dll_memtest_map, (const wchar16 *p, unsigned long long b), (p, b))
FWDV(qemu_dll_memtest_touch, (void *b, unsigned long long f0, unsigned long long t0), (b, f0, t0))
FWDV(qemu_dll_memtest_close, (void *b), (b))
FWD(int, qemu_dll_crashlog_install, (const wchar16 *p), (p))
FWD(const char *, qemu_dll_build_info, (void), ())

__declspec(dllexport) const char *qemu_router_engine(void) { load(); return eng_name; }
