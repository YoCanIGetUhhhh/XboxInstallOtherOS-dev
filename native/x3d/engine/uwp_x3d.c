/* Direct3D 9 programs in Linux that draw straight with the graphics card of the console: the library that draws, x3d.dll.
   It is loaded when the first program asks for it (see native/x3d/engine/x3d.c). */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <stdio.h>
#include "x3d-host.h"

__declspec(dllimport) HMODULE WINAPI LoadPackagedLibrary(LPCWSTR, DWORD);
void uwp_x3d_say(const char *text);         /* into the log, in ui/egl-helpers.c */
void uwp_x3d_ready(void);                   /* there is a new picture, in ui/egl-helpers.c */
int uwp_x3d_possible(void);                 /* the picture goes straight from the graphics card to the screen */
extern ID3D11Device *uwp_d3d_device;        /* the device of the graphics library, in native/uwp_d3d.c */

static const X3DHost *table;

const X3DHost *uwp_x3d_loaded(void) { return table; }
const X3DHost *uwp_x3d_host(void)
{
    static volatile LONG state;             /* 1: it is being loaded, 2: done */
    char v[8]; HMODULE m; const X3DHost *t; X3DTableFn f;
    if (state == 2) return table;
    if (!uwp_x3d_possible()) return NULL;   /* perhaps later */
    if (InterlockedCompareExchange(&state, 1, 0)) { while (state != 2) Sleep(1); return table; }
    if (GetEnvironmentVariableA("UWP_X3D", v, sizeof v) == 1 && v[0] == '0') uwp_x3d_say("switched off");
    else if (!(m = LoadPackagedLibrary(L"x3d.dll", 0))) { char s[80]; snprintf(s, sizeof s, "x3d.dll cannot be loaded: %lu", GetLastError()); uwp_x3d_say(s); }
    else if (!(f = (X3DTableFn)(void *)GetProcAddress(m, "x3dh_table")) || !(t = f()) || t->size != sizeof *t) uwp_x3d_say("x3d.dll is not the one that belongs to this engine");
    else { t->hooks(uwp_x3d_ready, uwp_x3d_say); table = t; }
    InterlockedExchange(&state, 2);
    return table;
}
/* The texture behind the handle, for the device of the graphics library */
void *uwp_x3d_texture(void *shared)
{
    static const IID iid = {0x6f15aaf2, 0xd208, 0x4e89, {0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c}};
    static int said; ID3D11Texture2D *t = NULL; HRESULT hr;
    if (!uwp_d3d_device || !shared) return NULL;
    hr = ID3D11Device_OpenSharedResource(uwp_d3d_device, (HANDLE)shared, &iid, (void **)&t);
    if (FAILED(hr) && said++ < 5) { char s[80]; snprintf(s, sizeof s, "a picture cannot be opened: 0x%08lx", (unsigned long)hr); uwp_x3d_say(s); }
    return SUCCEEDED(hr) ? t : NULL;
}
void uwp_x3d_texture_free(void *t) { if (t) ID3D11Texture2D_Release((ID3D11Texture2D *)t); }
