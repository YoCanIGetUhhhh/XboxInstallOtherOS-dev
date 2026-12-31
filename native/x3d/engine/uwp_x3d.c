/* Windows programs in Linux that draw straight with the graphics card of the console: the library that draws, x3d.dll.
   It is loaded when the first program asks for it (see native/x3d/engine/x3d.c). */
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include "x3d-host.h"

__declspec(dllimport) HMODULE WINAPI LoadPackagedLibrary(LPCWSTR, DWORD);
void uwp_x3d_say(const char *text);         /* into the log, in ui/uwp-x3d.c */
void uwp_x3d_kick(void);                    /* there is work for the graphics thread, in ui/uwp-x3d.c */
int uwp_x3d_room(uint32_t mb);              /* is there memory for something new, in ui/uwp-x3d.c */
void *uwp_x3d_possible(void);               /* the device of the graphics library if pictures go straight to the screen, in ui/uwp-x3d.c */
int uwp_env(const char *name, char *out, int cap);      /* native/uwp_jit.c */

static const X3DHost *table;

const X3DHost *uwp_x3d_loaded(void) { return table; }
const X3DHost *uwp_x3d_host(void)
{
    static volatile LONG state;             /* 1: it is being loaded, 2: done */
    char v[8] = ""; HMODULE m; const X3DHost *t; X3DTableFn f; void *device;
    if (state == 2) return table;
    if (!(device = uwp_x3d_possible())) return NULL;    /* perhaps later */
    if (InterlockedCompareExchange(&state, 1, 0)) { while (state != 2) Sleep(1); return table; }
    if (uwp_env("UWP_X3D", v, sizeof v) && v[0] == '0') uwp_x3d_say("switched off");
    else if (!(m = LoadPackagedLibrary(L"x3d.dll", 0))) { char s[80]; snprintf(s, sizeof s, "x3d.dll cannot be loaded: %lu", GetLastError()); uwp_x3d_say(s); }
    else if (!(f = (X3DTableFn)(void *)GetProcAddress(m, "x3dh_table")) || !(t = f()) || t->size != sizeof *t) uwp_x3d_say("x3d.dll is not the one that belongs to this engine");
    else { t->hooks(uwp_x3d_kick, uwp_x3d_say, uwp_x3d_room); if (t->start(device)) table = t; }
    InterlockedExchange(&state, 2);
    return table;
}
