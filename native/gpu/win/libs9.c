/* libs9.exe: a program that needs the libraries which games of 2005-2010 need; Windows loads them before the program starts. Says which file each of them is.
   mingw: -DCOBJMACROS -ld3dx9_27 -ld3d9 -ldinput8 -ldsound -lwinmm -lxinput1_3 -ldxguid -lole32 */
#define WIN32_LEAN_AND_MEAN
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <mmsystem.h>
#include <d3d9.h>
#include <dinput.h>
#include <dsound.h>
#include <xinput.h>
#include <stdio.h>
typedef struct { float m[16]; } M;
M *WINAPI D3DXMatrixMultiply(M *, const M *, const M *);
M *WINAPI D3DXMatrixPerspectiveFovLH(M *, float, float, float, float);
HRESULT WINAPI D3DXCompileShader(const char *, UINT, const void *, void *, const char *, const char *, DWORD, void **, void **, void **);
int main(void)
{
    static const char *names[] = { "d3d9.dll", "d3dx9_27.dll", "dinput8.dll", "dsound.dll", "winmm.dll", "xinput1_3.dll" };
    char p[MAX_PATH]; M a, b; IDirectInput8A *di = NULL; IDirectSound8 *ds = NULL; XINPUT_STATE x; void *code = NULL, *msg = NULL;
    printf("libs: start, %d bit\n", (int)sizeof(void *) * 8); fflush(stdout);
    for (int i = 0; i < 6; i++) {
        HMODULE h = GetModuleHandleA(names[i]); FILE *f; char t[64] = "";
        p[0] = 0; GetModuleFileNameA(h, p, sizeof p); f = fopen(p, "rb"); if (f) { fseek(f, 0x40, SEEK_SET); fread(t, 1, 32, f); fclose(f); }
        printf("libs: %s %s, %s\n", h ? "OK  " : "GONE", p, !strncmp(t, "Wine ", 5) ? "of Wine" : "not of Wine"); fflush(stdout);
    }
    D3DXMatrixPerspectiveFovLH(&a, 1.0f, 1.5f, 1.0f, 100.0f); D3DXMatrixMultiply(&b, &a, &a); printf("libs: numbers %.4f %.4f %.4f\n", b.m[0], b.m[5], b.m[10]); fflush(stdout);
    static const char s[] = "float4 main(float2 t : TEXCOORD0) : COLOR { return t.xyxy * 0.5; }";
    printf("libs: shader %lx\n", (unsigned long)D3DXCompileShader(s, sizeof s - 1, NULL, NULL, "main", "ps_2_0", 0, &code, &msg, NULL)); fflush(stdout);
    printf("libs: input %lx\n", (unsigned long)DirectInput8Create(GetModuleHandleA(NULL), DIRECTINPUT_VERSION, &IID_IDirectInput8A, (void **)&di, NULL)); fflush(stdout);
    printf("libs: sound %lx\n", (unsigned long)DirectSoundCreate8(NULL, &ds, NULL)); fflush(stdout);
    printf("libs: pad %lu\n", (unsigned long)XInputGetState(0, &x)); printf("libs: Direct3D 9 %d\n", Direct3DCreate9(D3D_SDK_VERSION) != NULL); printf("LIBS END\n"); return 0;
}
