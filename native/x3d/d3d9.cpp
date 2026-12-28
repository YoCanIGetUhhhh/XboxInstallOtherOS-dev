/* d3d9.dll for Windows programs that run in Wine inside this app's virtual machine.
   It does not draw anything itself. It keeps what a program can ask for (states, sizes, the memory of textures) and hands the rest over to
   the app, which draws with the graphics card of the console (see proto.h). So the slow, emulated processor has very little to do for a picture.
   On any other computer it steps aside and uses the d3d9.dll of the system. */
#define INITGUID
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d9.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <initializer_list>
#include "proto.h"

#ifndef D3DERR_INVALIDCALL
#error "d3d9.h"
#endif
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
#define FCC(a, b, c, d) ((D3DFORMAT)MAKEFOURCC(a, b, c, d))

void *operator new(size_t n) { void *p = calloc(1, n); if (!p) abort(); return p; }
#ifdef X3D_LOCAL       /* tests: what is gone must not be used any more */
static void gone(void *p) { if (p) memset(p, 0, _msize(p)); free(p); }
#else
#define gone free
#endif
void operator delete(void *p) noexcept { gone(p); }
void operator delete(void *p, size_t) noexcept { gone(p); }
extern "C" void __cxa_pure_virtual() { abort(); }

static bool log_on;
static void say(const char *f, ...)
{
    char s[400]; va_list v;
    if (!log_on) return;
    va_start(v, f); vsnprintf(s, sizeof s, f, v); va_end(v);
    fprintf(stderr, "x3d: %s\n", s); fflush(stderr);
}
static void note(const char *f, ...);       /* a line for the log of the app */
#define TODO() do { static int once; if (!once++) { say("not done: %s", __FUNCTION__); note("uses %s, which is not done yet", __FUNCTION__); } } while (0)

/* ---------- the way to the app ---------- */
#ifdef X3D_LOCAL
extern "C" void x3d_local(unsigned fn, X3DCall *c);      /* a test without the virtual machine: the drawing part is in this library too */
static inline void host(unsigned fn, X3DCall *c) { x3d_local(fn, c); }
#elif defined(X3D_NULL)
static inline void host(unsigned fn, X3DCall *c)        /* only to measure: nobody draws */
{
    unsigned a = 0, b, d, e = 0; __asm__ volatile("cpuid" : "+a"(a), "=b"(b), "+c"(e), "=d"(d) : : "memory", "cc");
    c->result[0] = fn == X3D_HELLO ? X3D_ANSWER : fn == X3D_READ || fn == X3D_QUERY; c->result[1] = fn == X3D_HELLO ? X3D_VERSION : 0; c->result[2] = 1;
}
#else
static inline void host(unsigned fn, X3DCall *c)
{
    unsigned a = X3D_LEAF, b = 0; uintptr_t d = (uintptr_t)c;
    __asm__ volatile("cpuid" : "+a"(a), "+b"(b), "+c"(fn), "+d"(d) : : "memory", "cc");
}
#endif

/* ---------- the log of the app: which program draws what, and why it ended ---------- */
static char program[64], stack_full[100]; static volatile LONG notes;
static void note(const char *f, ...)
{
    if (!program[0] || InterlockedIncrement(&notes) > 60) return; char s[360]; int k = snprintf(s, sizeof s, "%s ", program); va_list v; va_start(v, f); int n = vsnprintf(s + k, sizeof s - k, f, v); va_end(v); if (n < 0) return; n += k; if (n >= (int)sizeof s) n = sizeof s - 1;
    X3DCall c; memset(&c, 0, sizeof c); c.data = (uintptr_t)s; c.row = n; host(X3D_NOTE, &c); say("note: %s", s);
}
static const char *place(const void *at, char *s, size_t n)       /* module + offset. No lock of the loader is taken, the program may hold it */
{
    MEMORY_BASIC_INFORMATION m; WCHAR w[300]; char name[48] = ""; if (!VirtualQuery(at, &m, sizeof m) || m.State != MEM_COMMIT) { snprintf(s, n, "%p", at); return s; }
    typedef DWORD (WINAPI *Name)(HANDLE, void *, WCHAR *, DWORD); static Name f; static bool looked; if (!looked) { looked = true; f = (Name)GetProcAddress(GetModuleHandleA("kernel32.dll"), "K32GetMappedFileNameW"); }
    DWORD l = f && m.Type == MEM_IMAGE ? f(GetCurrentProcess(), m.AllocationBase, w, 299) : 0; if (l && l < 299) { w[l] = 0; const WCHAR *b = w; for (const WCHAR *p = w; *p; p++) if (*p == '\\' || *p == '/') b = p + 1; unsigned i = 0; for (; b[i] && i < 47; i++) name[i] = b[i] > 32 && b[i] < 127 ? (char)b[i] : '?'; name[i] = 0; }
    if (name[0]) snprintf(s, n, "%s+%lx", name, (unsigned long)((const char *)at - (const char *)m.AllocationBase)); else snprintf(s, n, "%p", at); return s;
}
static bool after_call(const void *v)      /* does this number from the stack look like the place after a call? */
{
    MEMORY_BASIC_INFORMATION m; const BYTE *p = (const BYTE *)v; if ((uintptr_t)v < 0x10000 || !VirtualQuery(v, &m, sizeof m) || m.State != MEM_COMMIT || !(m.Protect & 0xf0) || (const BYTE *)m.BaseAddress + 8 > p) return false;
    return p[-5] == 0xe8 || (p[-2] == 0xff && (p[-1] & 0x38) == 0x10) || (p[-3] == 0xff && (p[-2] & 0x38) == 0x10) || (p[-6] == 0xff && (p[-5] & 0x38) == 0x10);
}
static LONG CALLBACK seen(EXCEPTION_POINTERS *e)      /* an error of the program. Whether it catches it itself is not known here */
{
    static volatile LONG errors, thrown; const EXCEPTION_RECORD *r = e->ExceptionRecord; DWORD c = r->ExceptionCode; char a[80], b[80], t[260] = "";
    if (c == 0xc00000fd) { static X3DCall q; static int said; if (!said++) { q.data = (uintptr_t)stack_full; q.row = strlen(stack_full); host(X3D_NOTE, &q); } return EXCEPTION_CONTINUE_SEARCH; }        /* there is no room for more than this */
    if (c == 0xe06d7363) { if (InterlockedIncrement(&thrown) > 4) return EXCEPTION_CONTINUE_SEARCH; } else if (c >> 28 != 0xc || InterlockedIncrement(&errors) > 8) return EXCEPTION_CONTINUE_SEARCH;
#ifdef _WIN64
    uintptr_t *sp = (uintptr_t *)e->ContextRecord->Rsp;
#else
    uintptr_t *sp = (uintptr_t *)e->ContextRecord->Esp;
#endif
    MEMORY_BASIC_INFORMATION m; if (VirtualQuery(sp, &m, sizeof m) && m.State == MEM_COMMIT) { uintptr_t *end = (uintptr_t *)((char *)m.BaseAddress + m.RegionSize); size_t k = 0; int found = 0; for (int i = 0; i < 400 && sp + i < end && found < 5; i++) if (after_call((void *)sp[i])) { k += snprintf(t + k, sizeof t - k, found++ ? ", %s" : "; called from %s", place((void *)sp[i], b, sizeof b)); if (k >= sizeof t - 60) break; } }
    if (c == 0xc0000005 && r->NumberParameters > 1) snprintf(b, sizeof b, " (%s %p)", r->ExceptionInformation[0] == 1 ? "writes" : r->ExceptionInformation[0] == 8 ? "runs" : "reads", (void *)r->ExceptionInformation[1]); else b[0] = 0;
    note("has an error: %08lx at %s%s%s", c, place(r->ExceptionAddress, a, sizeof a), b, t); return EXCEPTION_CONTINUE_SEARCH;
}
static void notes_begin()
{
    if (program[0]) return; char p[MAX_PATH]; DWORD n = GetModuleFileNameA(NULL, p, sizeof p); p[n < sizeof p ? n : sizeof p - 1] = 0; const char *b = p; for (const char *q = p; *q; q++) if (*q == '\\' || *q == '/') b = q + 1;
    strncpy(program, *b ? b : "?", sizeof program - 1); snprintf(stack_full, sizeof stack_full, "%s has an error: c00000fd, its stack is full", program); note("begins with Direct3D 9, %d bit", (int)sizeof(void *) * 8); AddVectoredExceptionHandler(0, seen);
}
#ifndef X3D_LOCAL
extern "C" BOOL WINAPI DllMain(HINSTANCE, DWORD why, void *last) { if (why == DLL_PROCESS_DETACH && last && program[0]) { notes = 0; note("has ended by itself"); } return TRUE; }
#endif

/* ---------- formats ---------- */
static bool fmt_size(D3DFORMAT f, unsigned *bytes, unsigned *bw, unsigned *bh)
{
    *bw = *bh = 1;
    switch ((DWORD)f) {
    case D3DFMT_DXT1: case MAKEFOURCC('A', 'T', 'I', '1'): *bw = *bh = 4; *bytes = 8; return true;
    case D3DFMT_DXT2: case D3DFMT_DXT3: case D3DFMT_DXT4: case D3DFMT_DXT5: case MAKEFOURCC('A', 'T', 'I', '2'): *bw = *bh = 4; *bytes = 16; return true;
    case D3DFMT_UYVY: case D3DFMT_YUY2: case D3DFMT_R8G8_B8G8: case D3DFMT_G8R8_G8B8: *bw = 2; *bytes = 4; return true;
    case D3DFMT_A8R8G8B8: case D3DFMT_X8R8G8B8: case D3DFMT_A8B8G8R8: case D3DFMT_X8B8G8R8: case D3DFMT_A2R10G10B10: case D3DFMT_A2B10G10R10:
    case D3DFMT_G16R16: case D3DFMT_Q8W8V8U8: case D3DFMT_V16U16: case D3DFMT_X8L8V8U8: case D3DFMT_A2W10V10U10: case D3DFMT_R32F: case D3DFMT_G16R16F:
    case D3DFMT_D24S8: case D3DFMT_D24X8: case D3DFMT_D32: case D3DFMT_D24X4S4: case D3DFMT_D24FS8: case D3DFMT_D32F_LOCKABLE: case D3DFMT_INDEX32:
    case MAKEFOURCC('I', 'N', 'T', 'Z'): case MAKEFOURCC('D', 'F', '2', '4'): *bytes = 4; return true;
    case D3DFMT_R8G8B8: *bytes = 3; return true;
    case D3DFMT_R5G6B5: case D3DFMT_X1R5G5B5: case D3DFMT_A1R5G5B5: case D3DFMT_A4R4G4B4: case D3DFMT_X4R4G4B4: case D3DFMT_A8L8: case D3DFMT_V8U8: case D3DFMT_L6V5U5:
    case D3DFMT_A8R3G3B2: case D3DFMT_A8P8: case D3DFMT_L16: case D3DFMT_R16F: case D3DFMT_D16: case D3DFMT_D16_LOCKABLE: case D3DFMT_D15S1: case D3DFMT_INDEX16:
    case D3DFMT_CxV8U8: case MAKEFOURCC('D', 'F', '1', '6'): *bytes = 2; return true;
    case D3DFMT_A8: case D3DFMT_L8: case D3DFMT_P8: case D3DFMT_A4L4: case D3DFMT_R3G3B2: *bytes = 1; return true;
    case D3DFMT_A16B16G16R16: case D3DFMT_A16B16G16R16F: case D3DFMT_Q16W16V16U16: case D3DFMT_G32R32F: *bytes = 8; return true;
    case D3DFMT_A32B32G32R32F: *bytes = 16; return true;
    }
    return false;
}
static bool is_depth(D3DFORMAT f)
{
    switch ((DWORD)f) {
    case D3DFMT_D24S8: case D3DFMT_D24X8: case D3DFMT_D32: case D3DFMT_D24X4S4: case D3DFMT_D24FS8: case D3DFMT_D32F_LOCKABLE: case D3DFMT_D16: case D3DFMT_D16_LOCKABLE:
    case D3DFMT_D15S1: case MAKEFOURCC('I', 'N', 'T', 'Z'): case MAKEFOURCC('D', 'F', '2', '4'): case MAKEFOURCC('D', 'F', '1', '6'): return true;
    }
    return false;
}
/* What a texture can be: 1 a texture, 2 drawn into, 4 blending while drawing into it, 8 cube and volume too */
static unsigned fmt_use(D3DFORMAT f)
{
    switch ((DWORD)f) {
    case D3DFMT_A8R8G8B8: case D3DFMT_X8R8G8B8: case D3DFMT_A8B8G8R8: case D3DFMT_X8B8G8R8: case D3DFMT_R5G6B5: case D3DFMT_A1R5G5B5: case D3DFMT_X1R5G5B5:
    case D3DFMT_A2B10G10R10: case D3DFMT_A2R10G10B10: case D3DFMT_G16R16: case D3DFMT_A16B16G16R16: case D3DFMT_R16F: case D3DFMT_G16R16F: case D3DFMT_A16B16G16R16F:
    case D3DFMT_R32F: case D3DFMT_G32R32F: case D3DFMT_A32B32G32R32F: return 15;
    case D3DFMT_A4R4G4B4: case D3DFMT_X4R4G4B4: case D3DFMT_L8: case D3DFMT_A8L8: case D3DFMT_A8: case D3DFMT_A4L4: case D3DFMT_L16: case D3DFMT_V8U8: case D3DFMT_Q8W8V8U8:
    case D3DFMT_V16U16: case D3DFMT_L6V5U5: case D3DFMT_X8L8V8U8: case D3DFMT_DXT1: case D3DFMT_DXT2: case D3DFMT_DXT3: case D3DFMT_DXT4: case D3DFMT_DXT5: return 9;
    case MAKEFOURCC('A', 'T', 'I', '1'): case MAKEFOURCC('A', 'T', 'I', '2'): return 1;
    }
    return 0;
}

/* ---------- objects ---------- */
struct Device;
struct Priv { Priv *next; GUID id; DWORD flags, size; char data[1]; };
struct Object {
    volatile LONG ref = 0, uses = 0;    /* what the program holds; what holds it alive (the program counts once) */
    Device *dev; uint32_t handle = 0; Priv *priv = NULL; DWORD prio = 0;
    explicit Object(Device *d) : dev(d) {}
    virtual ~Object();
    ULONG take(); ULONG give();
    void hold() { InterlockedIncrement(&uses); }
    void drop() { if (!InterlockedDecrement(&uses)) delete this; }
    HRESULT priv_set(REFGUID id, const void *p, DWORD n, DWORD flags);
    HRESULT priv_get(REFGUID id, void *p, DWORD *n);
    HRESULT priv_free(REFGUID id);
};
template<class T> static inline void put(T *&slot, T *v) { if (v) v->hold(); T *o = slot; slot = v; if (o) o->drop(); }

#define REFS() \
    STDMETHODIMP_(ULONG) AddRef() override { return take(); } \
    STDMETHODIMP_(ULONG) Release() override { return give(); }
#define DEVICE() STDMETHODIMP GetDevice(IDirect3DDevice9 **p) override;
#define PRIVATE() \
    STDMETHODIMP SetPrivateData(REFGUID g, const void *p, DWORD n, DWORD f) override { return priv_set(g, p, n, f); } \
    STDMETHODIMP GetPrivateData(REFGUID g, void *p, DWORD *n) override { return priv_get(g, p, n); } \
    STDMETHODIMP FreePrivateData(REFGUID g) override { return priv_free(g); } \
    STDMETHODIMP_(DWORD) SetPriority(DWORD p) override { DWORD o = prio; prio = p; return o; } \
    STDMETHODIMP_(DWORD) GetPriority() override { return prio; } \
    STDMETHODIMP_(void) PreLoad() override { }
static HRESULT is_one_of(void *self, REFIID r, void **o, std::initializer_list<const IID *> l);

/* ---------- textures and surfaces: their sizes and their memory ---------- */
struct Level { unsigned w, h, d, pitch, slice, offset; };
struct Pic {
    unsigned kind, w, h, d, levels, faces, bytes, bw, bh, face_size;    /* kind: 0 2D, 1 cube, 2 volume, 3 a single surface */
    DWORD usage; D3DFORMAT fmt; D3DPOOL pool; D3DMULTISAMPLE_TYPE ms; DWORD msq;
    bool theirs;                                /* the memory belongs to the program */
    bool lockable, autogen, own;                /* own: made by the program itself, not a part of a swap chain */
    Level lv[15];
    char *mem;                                  /* the picture in the memory of the program */
    D3DBOX *box;                                /* for each face and level: what the app has not got yet (empty: Right is 0) */
    uint16_t open[6];                           /* levels that are locked */
    uint16_t stale[6];                          /* levels that the app has drawn into: the memory here is old */
    uint32_t bound, handle; DWORD lod; Device *dev; unsigned locks, evicted;

    void init(Device *dv, unsigned k, unsigned W, unsigned H, unsigned D, unsigned L, DWORD u, D3DFORMAT f, D3DPOOL p);
    void end();
    void need(); void use_memory(void *p) { if (p) { mem = (char *)p; theirs = true; } }
    D3DBOX &dirty(unsigned face, unsigned level) { return box[face * levels + level]; }
    void touch(unsigned face, unsigned level, const D3DBOX *b);
    HRESULT lock(unsigned face, unsigned level, void **bits, INT *pitch, INT *slice, const D3DBOX *b, DWORD flags);
    HRESULT unlock(unsigned face, unsigned level);
    void upload(unsigned face, unsigned level, const D3DBOX &b);
    void upload_new();
    void all_new() { for (unsigned f = 0; f < faces; f++) for (unsigned i = 0; i < levels; i++) touch(f, i, NULL); }
    void fetch(unsigned face, unsigned level);
    bool on_app() const { return pool == D3DPOOL_DEFAULT || pool == D3DPOOL_MANAGED; }
    char *at(unsigned face, unsigned level, unsigned x, unsigned y, unsigned z) { const Level &l = lv[level]; return mem + face * face_size + l.offset + z * l.slice + y / bh * l.pitch + x / bw * bytes; }
};

struct Surface : IDirect3DSurface9, Object {
    Pic *pic; unsigned face, level; Object *box_of; IUnknown *container;     /* box_of: the texture or the swap chain that it is a part of */
    Pic single; HDC dc = NULL; HBITMAP dib = NULL, dib_old = NULL; void *dib_bits = NULL;
    Surface(Device *d, Pic *p, unsigned f, unsigned l, Object *of, IUnknown *c) : Object(d), pic(p), face(f), level(l), box_of(of), container(c) {}
    ~Surface() override;
    ULONG app_take() { return box_of ? box_of->take() : take(); }
    STDMETHODIMP QueryInterface(REFIID r, void **o) override;
    STDMETHODIMP_(ULONG) AddRef() override { return app_take(); }
    STDMETHODIMP_(ULONG) Release() override { return box_of ? box_of->give() : give(); }
    DEVICE() PRIVATE()
    STDMETHODIMP_(D3DRESOURCETYPE) GetType() override { return D3DRTYPE_SURFACE; }
    STDMETHODIMP GetContainer(REFIID r, void **o) override;
    STDMETHODIMP GetDesc(D3DSURFACE_DESC *d) override;
    STDMETHODIMP LockRect(D3DLOCKED_RECT *l, const RECT *r, DWORD f) override;
    STDMETHODIMP UnlockRect() override;
    STDMETHODIMP GetDC(HDC *) override;
    STDMETHODIMP ReleaseDC(HDC) override;
    void hold_all() { if (box_of) box_of->hold(); else hold(); }
    void drop_all() { if (box_of) box_of->drop(); else drop(); }
};
static inline void put_surface(Surface *&slot, Surface *v) { if (v) v->hold_all(); Surface *o = slot; slot = v; if (o) o->drop_all(); }

struct Volume : IDirect3DVolume9, Object {
    Pic *pic; unsigned level; Object *box_of; IUnknown *container;
    Volume(Device *d, Pic *p, unsigned l, Object *of, IUnknown *c) : Object(d), pic(p), level(l), box_of(of), container(c) {}
    STDMETHODIMP QueryInterface(REFIID r, void **o) override;
    STDMETHODIMP_(ULONG) AddRef() override { return box_of->take(); }
    STDMETHODIMP_(ULONG) Release() override { return box_of->give(); }
    DEVICE()
    STDMETHODIMP SetPrivateData(REFGUID g, const void *p, DWORD n, DWORD f) override { return priv_set(g, p, n, f); }
    STDMETHODIMP GetPrivateData(REFGUID g, void *p, DWORD *n) override { return priv_get(g, p, n); }
    STDMETHODIMP FreePrivateData(REFGUID g) override { return priv_free(g); }
    STDMETHODIMP GetContainer(REFIID r, void **o) override { return container->QueryInterface(r, o); }
    STDMETHODIMP GetDesc(D3DVOLUME_DESC *d) override;
    STDMETHODIMP LockBox(D3DLOCKED_BOX *l, const D3DBOX *b, DWORD f) override;
    STDMETHODIMP UnlockBox() override { return pic->unlock(0, level); }
};

/* The three kinds of textures. The data comes right after the pointer of the interface in all of them: tex_of() */
struct TexObject : Object {
    Pic pic; Object **part = NULL;              /* its surfaces or volumes, made when they are wanted */
    D3DTEXTUREFILTERTYPE gen = D3DTEXF_LINEAR;
    explicit TexObject(Device *d) : Object(d) {}
    ~TexObject() override;
    Surface *surface(unsigned face, unsigned level, IUnknown *me);
};
template<class I> struct Tex : I, TexObject {
    explicit Tex(Device *d) : TexObject(d) {}
    REFS() DEVICE() PRIVATE()
    STDMETHODIMP_(DWORD) SetLOD(DWORD n) override;
    STDMETHODIMP_(DWORD) GetLOD() override { return pic.lod; }
    STDMETHODIMP_(DWORD) GetLevelCount() override { return pic.autogen ? 1 : pic.levels; }
    STDMETHODIMP SetAutoGenFilterType(D3DTEXTUREFILTERTYPE f) override { gen = f; return D3D_OK; }
    STDMETHODIMP_(D3DTEXTUREFILTERTYPE) GetAutoGenFilterType() override { return gen; }
    STDMETHODIMP_(void) GenerateMipSubLevels() override;
};
struct Tex2D : Tex<IDirect3DTexture9> {
    using Tex::Tex;
    STDMETHODIMP QueryInterface(REFIID r, void **o) override { return is_one_of((IDirect3DTexture9 *)this, r, o, { &IID_IUnknown, &IID_IDirect3DResource9, &IID_IDirect3DBaseTexture9, &IID_IDirect3DTexture9 }); }
    STDMETHODIMP_(D3DRESOURCETYPE) GetType() override { return D3DRTYPE_TEXTURE; }
    STDMETHODIMP GetLevelDesc(UINT l, D3DSURFACE_DESC *d) override { return l < pic.levels ? surface(0, l, (IDirect3DTexture9 *)this)->GetDesc(d) : D3DERR_INVALIDCALL; }
    STDMETHODIMP GetSurfaceLevel(UINT l, IDirect3DSurface9 **s) override { if (l >= GetLevelCount()) return D3DERR_INVALIDCALL; *s = surface(0, l, (IDirect3DTexture9 *)this); (*s)->AddRef(); return D3D_OK; }
    STDMETHODIMP LockRect(UINT l, D3DLOCKED_RECT *r, const RECT *b, DWORD f) override { return l < pic.levels ? surface(0, l, (IDirect3DTexture9 *)this)->LockRect(r, b, f) : D3DERR_INVALIDCALL; }
    STDMETHODIMP UnlockRect(UINT l) override { return l < pic.levels ? pic.unlock(0, l) : D3DERR_INVALIDCALL; }
    STDMETHODIMP AddDirtyRect(const RECT *r) override;
};
struct TexCube : Tex<IDirect3DCubeTexture9> {
    using Tex::Tex;
    STDMETHODIMP QueryInterface(REFIID r, void **o) override { return is_one_of((IDirect3DCubeTexture9 *)this, r, o, { &IID_IUnknown, &IID_IDirect3DResource9, &IID_IDirect3DBaseTexture9, &IID_IDirect3DCubeTexture9 }); }
    STDMETHODIMP_(D3DRESOURCETYPE) GetType() override { return D3DRTYPE_CUBETEXTURE; }
    STDMETHODIMP GetLevelDesc(UINT l, D3DSURFACE_DESC *d) override { return l < pic.levels ? surface(0, l, (IDirect3DCubeTexture9 *)this)->GetDesc(d) : D3DERR_INVALIDCALL; }
    STDMETHODIMP GetCubeMapSurface(D3DCUBEMAP_FACES c, UINT l, IDirect3DSurface9 **s) override { if (l >= GetLevelCount() || (unsigned)c > 5) return D3DERR_INVALIDCALL; *s = surface(c, l, (IDirect3DCubeTexture9 *)this); (*s)->AddRef(); return D3D_OK; }
    STDMETHODIMP LockRect(D3DCUBEMAP_FACES c, UINT l, D3DLOCKED_RECT *r, const RECT *b, DWORD f) override { return l < pic.levels && (unsigned)c < 6 ? surface(c, l, (IDirect3DCubeTexture9 *)this)->LockRect(r, b, f) : D3DERR_INVALIDCALL; }
    STDMETHODIMP UnlockRect(D3DCUBEMAP_FACES c, UINT l) override { return l < pic.levels && (unsigned)c < 6 ? pic.unlock(c, l) : D3DERR_INVALIDCALL; }
    STDMETHODIMP AddDirtyRect(D3DCUBEMAP_FACES c, const RECT *r) override;
};
struct TexVolume : Tex<IDirect3DVolumeTexture9> {
    using Tex::Tex;
    Volume *volume(unsigned l);
    STDMETHODIMP QueryInterface(REFIID r, void **o) override { return is_one_of((IDirect3DVolumeTexture9 *)this, r, o, { &IID_IUnknown, &IID_IDirect3DResource9, &IID_IDirect3DBaseTexture9, &IID_IDirect3DVolumeTexture9 }); }
    STDMETHODIMP_(D3DRESOURCETYPE) GetType() override { return D3DRTYPE_VOLUMETEXTURE; }
    STDMETHODIMP GetLevelDesc(UINT l, D3DVOLUME_DESC *d) override { return l < pic.levels ? volume(l)->GetDesc(d) : D3DERR_INVALIDCALL; }
    STDMETHODIMP GetVolumeLevel(UINT l, IDirect3DVolume9 **v) override { if (l >= pic.levels) return D3DERR_INVALIDCALL; *v = volume(l); (*v)->AddRef(); return D3D_OK; }
    STDMETHODIMP LockBox(UINT l, D3DLOCKED_BOX *r, const D3DBOX *b, DWORD f) override { return l < pic.levels ? volume(l)->LockBox(r, b, f) : D3DERR_INVALIDCALL; }
    STDMETHODIMP UnlockBox(UINT l) override { return l < pic.levels ? pic.unlock(0, l) : D3DERR_INVALIDCALL; }
    STDMETHODIMP AddDirtyBox(const D3DBOX *b) override;
};
static inline TexObject *tex_of(IDirect3DBaseTexture9 *t) { return t ? static_cast<TexObject *>(reinterpret_cast<Tex2D *>(t)) : NULL; }

/* ---------- vertices, indices, programs, questions ---------- */
struct BufObject : Object {
    unsigned size = 0; DWORD usage = 0, fvf = 0; D3DPOOL pool = D3DPOOL_DEFAULT; D3DFORMAT fmt = D3DFMT_VERTEXDATA; char *mem = NULL; unsigned lo = ~0u, hi = 0; int locks = 0, how = 0;     /* how: 1 all is new, 2 only this part */
    explicit BufObject(Device *d) : Object(d) {}
    ~BufObject() override;
    HRESULT lock(UINT o, UINT n, void **p, DWORD f);
    HRESULT unlock();
    void push(unsigned from, unsigned to);
};
struct VBuf : IDirect3DVertexBuffer9, BufObject {
    using BufObject::BufObject;
    REFS() DEVICE() PRIVATE()
    STDMETHODIMP QueryInterface(REFIID r, void **o) override { return is_one_of((IDirect3DVertexBuffer9 *)this, r, o, { &IID_IUnknown, &IID_IDirect3DResource9, &IID_IDirect3DVertexBuffer9 }); }
    STDMETHODIMP_(D3DRESOURCETYPE) GetType() override { return D3DRTYPE_VERTEXBUFFER; }
    STDMETHODIMP Lock(UINT o, UINT n, void **p, DWORD f) override { return lock(o, n, p, f); }
    STDMETHODIMP Unlock() override { return unlock(); }
    STDMETHODIMP GetDesc(D3DVERTEXBUFFER_DESC *d) override { d->Format = D3DFMT_VERTEXDATA; d->Type = D3DRTYPE_VERTEXBUFFER; d->Usage = usage; d->Pool = pool; d->Size = size; d->FVF = fvf; return D3D_OK; }
};
struct IBuf : IDirect3DIndexBuffer9, BufObject {
    using BufObject::BufObject;
    REFS() DEVICE() PRIVATE()
    STDMETHODIMP QueryInterface(REFIID r, void **o) override { return is_one_of((IDirect3DIndexBuffer9 *)this, r, o, { &IID_IUnknown, &IID_IDirect3DResource9, &IID_IDirect3DIndexBuffer9 }); }
    STDMETHODIMP_(D3DRESOURCETYPE) GetType() override { return D3DRTYPE_INDEXBUFFER; }
    STDMETHODIMP Lock(UINT o, UINT n, void **p, DWORD f) override { return lock(o, n, p, f); }
    STDMETHODIMP Unlock() override { return unlock(); }
    STDMETHODIMP GetDesc(D3DINDEXBUFFER_DESC *d) override { d->Format = fmt; d->Type = D3DRTYPE_INDEXBUFFER; d->Usage = usage; d->Pool = pool; d->Size = size; return D3D_OK; }
};
struct Decl : IDirect3DVertexDeclaration9, Object {
    D3DVERTEXELEMENT9 e[MAXD3DDECLLENGTH + 1]; unsigned n = 0; DWORD fvf = 0;     /* n with the end */
    using Object::Object;
    REFS() DEVICE()
    STDMETHODIMP QueryInterface(REFIID r, void **o) override { return is_one_of((IDirect3DVertexDeclaration9 *)this, r, o, { &IID_IUnknown, &IID_IDirect3DVertexDeclaration9 }); }
    STDMETHODIMP GetDeclaration(D3DVERTEXELEMENT9 *p, UINT *c) override { if (!c) return D3DERR_INVALIDCALL; *c = n; if (p) memcpy(p, e, n * sizeof *e); return D3D_OK; }
};
template<class I> struct Program : I, Object {
    DWORD *code = NULL; unsigned words = 0;
    explicit Program(Device *d) : Object(d) {}
    ~Program() override { free(code); }
    REFS() DEVICE()
    STDMETHODIMP QueryInterface(REFIID r, void **o) override { return is_one_of((I *)this, r, o, { &IID_IUnknown, &__uuidof(I) }); }
    STDMETHODIMP GetFunction(void *p, UINT *n) override { if (!n) return D3DERR_INVALIDCALL; if (!p) { *n = words * 4; return D3D_OK; } if (*n < words * 4) return D3DERR_INVALIDCALL; memcpy(p, code, words * 4); return D3D_OK; }
};
typedef Program<IDirect3DVertexShader9> VShader; typedef Program<IDirect3DPixelShader9> PShader;
struct Query : IDirect3DQuery9, Object {
    D3DQUERYTYPE type; uint32_t id = 0; bool asked = false, begun = false, known = false; uint64_t value = 0;
    Query(Device *d, D3DQUERYTYPE t) : Object(d), type(t) {}
    REFS() DEVICE()
    STDMETHODIMP QueryInterface(REFIID r, void **o) override { return is_one_of((IDirect3DQuery9 *)this, r, o, { &IID_IUnknown, &IID_IDirect3DQuery9 }); }
    STDMETHODIMP_(D3DQUERYTYPE) GetType() override { return type; }
    STDMETHODIMP_(DWORD) GetDataSize() override { return type == D3DQUERYTYPE_TIMESTAMP || type == D3DQUERYTYPE_TIMESTAMPFREQ ? 8 : 4; }
    STDMETHODIMP Issue(DWORD f) override;
    STDMETHODIMP GetData(void *p, DWORD n, DWORD f) override;
};

/* ---------- the state of a device ---------- */
#define SAMPLERS 20         /* 16 of pixel programs, 4 of vertex programs */
#define MATRICES 266        /* 0 view, 1 projection, 2 to 9 textures, 10.. world */
struct LightOf { DWORD index; bool set, on; D3DLIGHT9 l; };
struct State {
    DWORD rs[256], ss[SAMPLERS][14], tss[8][33]; IDirect3DBaseTexture9 *tex[SAMPLERS];
    struct { VBuf *vb; UINT offset, stride, freq; } stream[16];
    IBuf *ib; Decl *decl; DWORD fvf; VShader *vs; PShader *ps;
    float vsf[256][4]; int vsi[16][4]; BOOL vsb[16]; float psf[224][4]; int psi[16][4]; BOOL psb[16];
    D3DMATRIX tr[MATRICES]; LightOf *light; unsigned lights; D3DMATERIAL9 mat; D3DVIEWPORT9 vp; RECT sc; float clip[6][4];
};
struct Bits { uint32_t w[9]; void set(unsigned i) { w[i >> 5] |= 1u << (i & 31); } bool has(unsigned i) const { return w[i >> 5] >> (i & 31) & 1; } };
struct Mask {
    Bits rs, vsf, psf, tr; uint32_t ss[SAMPLERS]; uint64_t tss[8]; uint32_t tex, stream, freq, vsi, vsb, psi, psb, clip; bool ib, decl, vs, ps, lights, mat, vp, sc;
};
struct StateBlock : IDirect3DStateBlock9, Object {
    State st; Mask m; bool recorded = false;
    explicit StateBlock(Device *d) : Object(d) { memset(&st, 0, sizeof st); memset(&m, 0, sizeof m); }
    ~StateBlock() override;
    REFS() DEVICE()
    STDMETHODIMP QueryInterface(REFIID r, void **o) override { return is_one_of((IDirect3DStateBlock9 *)this, r, o, { &IID_IUnknown, &IID_IDirect3DStateBlock9 }); }
    STDMETHODIMP Capture() override;
    STDMETHODIMP Apply() override;
};
static LightOf *light_of(State &s, DWORD index, bool make)
{
    for (unsigned i = 0; i < s.lights; i++) if (s.light[i].index == index) return &s.light[i];
    if (!make) return NULL;
    s.light = (LightOf *)realloc(s.light, (s.lights + 1) * sizeof *s.light); LightOf *l = &s.light[s.lights++]; memset(l, 0, sizeof *l); l->index = index;
    l->l.Type = D3DLIGHT_DIRECTIONAL; l->l.Diffuse.r = l->l.Diffuse.g = l->l.Diffuse.b = 1; l->l.Direction.z = 1; return l;
}
static void state_free(State &s)
{
    for (unsigned i = 0; i < SAMPLERS; i++) if (s.tex[i]) tex_of(s.tex[i])->drop();
    for (unsigned i = 0; i < 16; i++) if (s.stream[i].vb) s.stream[i].vb->drop();
    if (s.ib) s.ib->drop(); if (s.decl) s.decl->drop(); if (s.vs) s.vs->drop(); if (s.ps) s.ps->drop();
    free(s.light); memset(&s, 0, sizeof s);
}
static inline DWORD bits_of(float f) { DWORD d; memcpy(&d, &f, 4); return d; }
static void state_defaults(State &s, bool depth)
{
    DWORD *r = s.rs; memset(r, 0, sizeof s.rs);
    r[D3DRS_ZENABLE] = depth; r[D3DRS_FILLMODE] = D3DFILL_SOLID; r[D3DRS_SHADEMODE] = D3DSHADE_GOURAUD; r[D3DRS_ZWRITEENABLE] = 1; r[D3DRS_LASTPIXEL] = 1;
    r[D3DRS_SRCBLEND] = D3DBLEND_ONE; r[D3DRS_DESTBLEND] = D3DBLEND_ZERO; r[D3DRS_CULLMODE] = D3DCULL_CCW; r[D3DRS_ZFUNC] = D3DCMP_LESSEQUAL; r[D3DRS_ALPHAFUNC] = D3DCMP_ALWAYS;
    r[D3DRS_FOGEND] = r[D3DRS_FOGDENSITY] = bits_of(1); r[D3DRS_STENCILFAIL] = r[D3DRS_STENCILZFAIL] = r[D3DRS_STENCILPASS] = D3DSTENCILOP_KEEP; r[D3DRS_STENCILFUNC] = D3DCMP_ALWAYS;
    r[D3DRS_STENCILMASK] = r[D3DRS_STENCILWRITEMASK] = r[D3DRS_TEXTUREFACTOR] = 0xffffffff; r[D3DRS_CLIPPING] = r[D3DRS_LIGHTING] = r[D3DRS_COLORVERTEX] = r[D3DRS_LOCALVIEWER] = 1;
    r[D3DRS_DIFFUSEMATERIALSOURCE] = D3DMCS_COLOR1; r[D3DRS_SPECULARMATERIALSOURCE] = D3DMCS_COLOR2; r[D3DRS_POINTSIZE] = r[D3DRS_POINTSIZE_MIN] = r[D3DRS_POINTSCALE_A] = bits_of(1);
    r[D3DRS_MULTISAMPLEANTIALIAS] = 1; r[D3DRS_MULTISAMPLEMASK] = 0xffffffff; r[D3DRS_DEBUGMONITORTOKEN] = 0xbaadcafe; r[D3DRS_POINTSIZE_MAX] = bits_of(256);
    r[D3DRS_COLORWRITEENABLE] = r[D3DRS_COLORWRITEENABLE1] = r[D3DRS_COLORWRITEENABLE2] = r[D3DRS_COLORWRITEENABLE3] = 15; r[D3DRS_BLENDOP] = r[D3DRS_BLENDOPALPHA] = D3DBLENDOP_ADD;
    r[D3DRS_POSITIONDEGREE] = D3DDEGREE_CUBIC; r[D3DRS_NORMALDEGREE] = D3DDEGREE_LINEAR; r[D3DRS_MINTESSELLATIONLEVEL] = r[D3DRS_MAXTESSELLATIONLEVEL] = r[D3DRS_ADAPTIVETESS_Z] = bits_of(1);
    r[D3DRS_CCW_STENCILFAIL] = r[D3DRS_CCW_STENCILZFAIL] = r[D3DRS_CCW_STENCILPASS] = D3DSTENCILOP_KEEP; r[D3DRS_CCW_STENCILFUNC] = D3DCMP_ALWAYS; r[D3DRS_BLENDFACTOR] = 0xffffffff;
    r[D3DRS_SRCBLENDALPHA] = D3DBLEND_ONE; r[D3DRS_DESTBLENDALPHA] = D3DBLEND_ZERO;
    for (unsigned i = 0; i < SAMPLERS; i++) {
        DWORD *q = s.ss[i]; memset(q, 0, sizeof s.ss[i]); q[D3DSAMP_ADDRESSU] = q[D3DSAMP_ADDRESSV] = q[D3DSAMP_ADDRESSW] = D3DTADDRESS_WRAP;
        q[D3DSAMP_MAGFILTER] = q[D3DSAMP_MINFILTER] = D3DTEXF_POINT; q[D3DSAMP_MAXANISOTROPY] = 1;
    }
    for (unsigned i = 0; i < 8; i++) {
        DWORD *t = s.tss[i]; memset(t, 0, sizeof s.tss[i]); t[D3DTSS_COLOROP] = i ? D3DTOP_DISABLE : D3DTOP_MODULATE; t[D3DTSS_ALPHAOP] = i ? D3DTOP_DISABLE : D3DTOP_SELECTARG1;
        t[D3DTSS_COLORARG1] = t[D3DTSS_ALPHAARG1] = D3DTA_TEXTURE; t[D3DTSS_COLORARG2] = t[D3DTSS_ALPHAARG2] = t[D3DTSS_COLORARG0] = t[D3DTSS_ALPHAARG0] = t[D3DTSS_RESULTARG] = D3DTA_CURRENT;
        t[D3DTSS_TEXCOORDINDEX] = i;
    }
    for (unsigned i = 0; i < MATRICES; i++) { memset(&s.tr[i], 0, sizeof s.tr[i]); for (unsigned k = 0; k < 4; k++) s.tr[i].m[k][k] = 1; }
    for (unsigned i = 0; i < 16; i++) s.stream[i].freq = 1;
    memset(s.vsf, 0, (char *)s.tr - (char *)s.vsf); memset(&s.mat, 0, sizeof s.mat); memset(s.clip, 0, sizeof s.clip); free(s.light); s.light = NULL; s.lights = 0;
}
static int matrix_of(DWORD t)
{
    if (t == D3DTS_VIEW) return 0; if (t == D3DTS_PROJECTION) return 1; if (t >= D3DTS_TEXTURE0 && t <= D3DTS_TEXTURE7) return 2 + t - D3DTS_TEXTURE0; if (t >= 256 && t < 512) return 10 + t - 256; return -1;
}
static int sampler_of(DWORD s) { return s < 16 ? (int)s : s >= D3DVERTEXTEXTURESAMPLER0 && s <= D3DVERTEXTEXTURESAMPLER3 ? (int)(16 + s - D3DVERTEXTEXTURESAMPLER0) : -1; }

/* ---------- the device ---------- */
struct SwapChain : IDirect3DSwapChain9Ex, Object {
    D3DPRESENT_PARAMETERS pp; Surface *back[4] = {}; unsigned backs = 0; HWND win = NULL; bool holds_device;
    SwapChain(Device *d, bool extra) : Object(d), holds_device(extra) {}
    ~SwapChain() override;
    void make(D3DPRESENT_PARAMETERS *p); void clear();
    STDMETHODIMP_(ULONG) AddRef() override { return take(); }
    STDMETHODIMP_(ULONG) Release() override { return give(); }
    DEVICE()
    STDMETHODIMP QueryInterface(REFIID r, void **o) override { return is_one_of((IDirect3DSwapChain9Ex *)this, r, o, { &IID_IUnknown, &IID_IDirect3DSwapChain9, &IID_IDirect3DSwapChain9Ex }); }
    STDMETHODIMP Present(const RECT *s, const RECT *d, HWND w, const RGNDATA *, DWORD f) override;
    STDMETHODIMP GetFrontBufferData(IDirect3DSurface9 *) override;
    STDMETHODIMP GetBackBuffer(UINT i, D3DBACKBUFFER_TYPE, IDirect3DSurface9 **s) override { if (!s || i >= backs) return D3DERR_INVALIDCALL; *s = back[i]; back[i]->AddRef(); return D3D_OK; }
    STDMETHODIMP GetRasterStatus(D3DRASTER_STATUS *r) override;
    STDMETHODIMP GetDisplayMode(D3DDISPLAYMODE *m) override;
    STDMETHODIMP GetPresentParameters(D3DPRESENT_PARAMETERS *p) override { *p = pp; return D3D_OK; }
    STDMETHODIMP GetLastPresentCount(UINT *n) override;
    STDMETHODIMP GetPresentStats(D3DPRESENTSTATS *s) override { memset(s, 0, sizeof *s); return D3D_OK; }
    STDMETHODIMP GetDisplayModeEx(D3DDISPLAYMODEEX *m, D3DDISPLAYROTATION *r) override;
};

struct D3D : IDirect3D9Ex {
    volatile LONG ref = 1; bool ex;
    explicit D3D(bool e) : ex(e) {}
    STDMETHODIMP QueryInterface(REFIID r, void **o) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&ref); }
    STDMETHODIMP_(ULONG) Release() override { LONG n = InterlockedDecrement(&ref); if (!n) delete this; return n; }
    virtual ~D3D() {}
    STDMETHODIMP RegisterSoftwareDevice(void *) override { return D3D_OK; }
    STDMETHODIMP_(UINT) GetAdapterCount() override { return 1; }
    STDMETHODIMP GetAdapterIdentifier(UINT a, DWORD f, D3DADAPTER_IDENTIFIER9 *i) override;
    STDMETHODIMP_(UINT) GetAdapterModeCount(UINT a, D3DFORMAT f) override;
    STDMETHODIMP EnumAdapterModes(UINT a, D3DFORMAT f, UINT n, D3DDISPLAYMODE *m) override;
    STDMETHODIMP GetAdapterDisplayMode(UINT a, D3DDISPLAYMODE *m) override;
    STDMETHODIMP CheckDeviceType(UINT a, D3DDEVTYPE t, D3DFORMAT d, D3DFORMAT b, BOOL w) override;
    STDMETHODIMP CheckDeviceFormat(UINT a, D3DDEVTYPE t, D3DFORMAT m, DWORD u, D3DRESOURCETYPE r, D3DFORMAT f) override;
    STDMETHODIMP CheckDeviceMultiSampleType(UINT a, D3DDEVTYPE t, D3DFORMAT f, BOOL w, D3DMULTISAMPLE_TYPE m, DWORD *q) override;
    STDMETHODIMP CheckDepthStencilMatch(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT r, D3DFORMAT d) override { return is_depth(d) && d != D3DFMT_D32 && (fmt_use(r) & 2) ? D3D_OK : D3DERR_NOTAVAILABLE; }
    STDMETHODIMP CheckDeviceFormatConversion(UINT, D3DDEVTYPE, D3DFORMAT s, D3DFORMAT d) override { return (fmt_use(s) & 2) && (fmt_use(d) & 2) ? D3D_OK : D3DERR_NOTAVAILABLE; }
    STDMETHODIMP GetDeviceCaps(UINT a, D3DDEVTYPE t, D3DCAPS9 *c) override;
    STDMETHODIMP_(HMONITOR) GetAdapterMonitor(UINT a) override { POINT p = { 0, 0 }; return a ? NULL : MonitorFromPoint(p, MONITOR_DEFAULTTOPRIMARY); }
    STDMETHODIMP CreateDevice(UINT a, D3DDEVTYPE t, HWND w, DWORD f, D3DPRESENT_PARAMETERS *p, IDirect3DDevice9 **d) override;
    STDMETHODIMP_(UINT) GetAdapterModeCountEx(UINT a, const D3DDISPLAYMODEFILTER *f) override { return GetAdapterModeCount(a, f ? f->Format : D3DFMT_X8R8G8B8); }
    STDMETHODIMP EnumAdapterModesEx(UINT a, const D3DDISPLAYMODEFILTER *f, UINT n, D3DDISPLAYMODEEX *m) override;
    STDMETHODIMP GetAdapterDisplayModeEx(UINT a, D3DDISPLAYMODEEX *m, D3DDISPLAYROTATION *r) override;
    STDMETHODIMP CreateDeviceEx(UINT a, D3DDEVTYPE t, HWND w, DWORD f, D3DPRESENT_PARAMETERS *p, D3DDISPLAYMODEEX *, IDirect3DDevice9Ex **d) override;
    STDMETHODIMP GetAdapterLUID(UINT, LUID *l) override { l->LowPart = 0x3d9; l->HighPart = 0; return D3D_OK; }
};

struct Device : IDirect3DDevice9Ex {
    volatile LONG ref = 1; D3D *d3d; bool ex, dying = false; D3DDEVICE_CREATION_PARAMETERS cp; CRITICAL_SECTION cs; bool many;     /* many: used by several threads */
    uint32_t id; uint32_t *buf, *cur, *end; uint32_t *spare = NULL; unsigned spares = 0, spare_max = 0; uint32_t next_handle = 1, next_question = 1;
    State st; StateBlock *rec = NULL; Surface *rt[4] = {}, *ds = NULL; SwapChain *chain = NULL; Surface *auto_ds = NULL;
    uint32_t vram = 0; uint32_t tex_new = 0; unsigned evictions = 0, open_bufs = 0; bool scene = false; UINT shown = 0, latency = 2; DWORD ref_dialog = 0; float npatch = 0; BOOL softvp = FALSE;
    Decl **fvfs = NULL; unsigned nfvfs = 0;
    HWND win = NULL; bool wide = false, repaint = true, full = false, away = false; unsigned fw = 0, fh = 0; LONG style = 0, exstyle = 0; DWORD painted = 0; HCURSOR cursor = NULL; BOOL cursor_on = FALSE;

    Device(D3D *d, bool e, UINT a, D3DDEVTYPE t, HWND w, DWORD f);
    virtual ~Device() {}
    HRESULT start(D3DPRESENT_PARAMETERS *p); void stop();

    /* the stream */
    void send(const void *data, uint32_t row, uint32_t rows, uint32_t slices, uint32_t pitch, uint32_t slice_pitch, uint32_t *result = NULL);
    void flush() { if (cur != buf) send(NULL, 0, 0, 0, 0, 0); }
    uint32_t *cmd(unsigned op, unsigned words) { if (__builtin_expect(cur + words + 1 > end, 0)) flush(); uint32_t *p = cur; *p = op | words << 8; cur += words + 1; return p + 1; }
    uint32_t *far_cmd(unsigned op, unsigned words) { uint32_t *p = cmd(op, words + 1); p[-1] = op | X3D_FAR << 8; p[0] = words; return p + 1; }    /* the next send() has the data */
    void cmd1(unsigned op, uint32_t a) { cmd(op, 1)[0] = a; }
    void cmd2(unsigned op, uint32_t a, uint32_t b) { uint32_t *p = cmd(op, 2); p[0] = a; p[1] = b; }
    void cmd3(unsigned op, uint32_t a, uint32_t b, uint32_t c) { uint32_t *p = cmd(op, 3); p[0] = a; p[1] = b; p[2] = c; }
    uint32_t handle() { return spares ? spare[--spares] : next_handle++; }
    void free_handle(uint32_t h) { cmd1(X3D_C_FREE, h); if (spares == spare_max) { spare_max = spare_max ? spare_max * 2 : 256; spare = (uint32_t *)realloc(spare, spare_max * 4); } spare[spares++] = h; }
    void read(uint32_t handle, unsigned part, const D3DBOX &b, void *to, unsigned row, unsigned rows, unsigned pitch, unsigned slice_pitch);
    void pull_new_textures();
    inline bool drawing() { if (__builtin_expect(tex_new != 0, 0)) pull_new_textures(); return true; }
    void in_use(Pic *p, unsigned face, unsigned level);       /* the app goes on drawing into it: what was read gets old again */
    void after_up(UINT stride) { StateBlock *r = rec; rec = NULL; SetStreamSource(0, NULL, 0, 0); st.stream[0].offset = 0; st.stream[0].stride = stride; rec = r; }     /* drawing from memory leaves stream 0 empty */
    void all_state(); void push_open(unsigned first, unsigned n, unsigned istart, unsigned icount);

    /* the window */
    void hook(HWND w); void unhook(); void paint_key(HWND w); void go_full(D3DPRESENT_PARAMETERS *p); void leave_full(); void place_full();
    HRESULT show(SwapChain *c, const RECT *s, const RECT *d, HWND w, DWORD flags);
    LRESULT message(HWND w, UINT m, WPARAM a, LPARAM b);

    Pic *new_pic(Pic *p, unsigned kind, unsigned w, unsigned h, unsigned d, unsigned levels, DWORD usage, D3DFORMAT f, D3DPOOL pool, D3DMULTISAMPLE_TYPE ms, DWORD msq, bool lockable);
    Surface *new_surface(unsigned w, unsigned h, DWORD usage, D3DFORMAT f, D3DPOOL pool, D3DMULTISAMPLE_TYPE ms, DWORD msq, bool lockable);
    Decl *new_decl(const D3DVERTEXELEMENT9 *e);
    HRESULT set_rt(unsigned i, Surface *s); HRESULT set_ds(Surface *s);

    STDMETHODIMP QueryInterface(REFIID r, void **o) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&ref); }
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP TestCooperativeLevel() override { return D3D_OK; }
    STDMETHODIMP_(UINT) GetAvailableTextureMem() override { return vram < 0x3c000000 ? (0x40000000 - vram) & ~0xfffffu : 0x4000000; }     /* old programs divide it up among their pictures */
    STDMETHODIMP EvictManagedResources() override;
    STDMETHODIMP GetDirect3D(IDirect3D9 **p) override { *p = d3d; d3d->AddRef(); return D3D_OK; }
    STDMETHODIMP GetDeviceCaps(D3DCAPS9 *c) override { return d3d->GetDeviceCaps(0, cp.DeviceType, c); }
    STDMETHODIMP GetDisplayMode(UINT, D3DDISPLAYMODE *m) override { return d3d->GetAdapterDisplayMode(0, m); }
    STDMETHODIMP GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS *p) override { *p = cp; return D3D_OK; }
    STDMETHODIMP SetCursorProperties(UINT x, UINT y, IDirect3DSurface9 *s) override;
    STDMETHODIMP_(void) SetCursorPosition(int x, int y, DWORD) override { POINT p; if (!GetCursorPos(&p) || p.x != x || p.y != y) SetCursorPos(x, y); }
    STDMETHODIMP_(BOOL) ShowCursor(BOOL on) override { if (!cursor) return FALSE; BOOL o = cursor_on; cursor_on = on; if (cursor) ::SetCursor(on ? cursor : NULL); return o; }
    STDMETHODIMP CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS *p, IDirect3DSwapChain9 **c) override;
    STDMETHODIMP GetSwapChain(UINT i, IDirect3DSwapChain9 **c) override { if (!c) return D3DERR_INVALIDCALL; *c = NULL; if (i) return D3DERR_INVALIDCALL; *c = chain; chain->AddRef(); return D3D_OK; }
    STDMETHODIMP_(UINT) GetNumberOfSwapChains() override { return 1; }
    STDMETHODIMP Reset(D3DPRESENT_PARAMETERS *p) override;
    STDMETHODIMP Present(const RECT *s, const RECT *d, HWND w, const RGNDATA *r) override { return chain->Present(s, d, w, r, 0); }
    STDMETHODIMP GetBackBuffer(UINT c, UINT i, D3DBACKBUFFER_TYPE t, IDirect3DSurface9 **s) override { if (!s) return D3DERR_INVALIDCALL; *s = NULL; return c ? D3DERR_INVALIDCALL : chain->GetBackBuffer(i, t, s); }
    STDMETHODIMP GetRasterStatus(UINT, D3DRASTER_STATUS *r) override { return chain->GetRasterStatus(r); }
    STDMETHODIMP SetDialogBoxMode(BOOL) override { return D3D_OK; }
    STDMETHODIMP_(void) SetGammaRamp(UINT, DWORD, const D3DGAMMARAMP *) override { TODO(); }
    STDMETHODIMP_(void) GetGammaRamp(UINT, D3DGAMMARAMP *g) override { for (int i = 0; i < 256; i++) g->red[i] = g->green[i] = g->blue[i] = i * 257; }
    STDMETHODIMP CreateTexture(UINT w, UINT h, UINT l, DWORD u, D3DFORMAT f, D3DPOOL p, IDirect3DTexture9 **t, HANDLE *s) override;
    STDMETHODIMP CreateVolumeTexture(UINT w, UINT h, UINT d, UINT l, DWORD u, D3DFORMAT f, D3DPOOL p, IDirect3DVolumeTexture9 **t, HANDLE *s) override;
    STDMETHODIMP CreateCubeTexture(UINT e, UINT l, DWORD u, D3DFORMAT f, D3DPOOL p, IDirect3DCubeTexture9 **t, HANDLE *s) override;
    STDMETHODIMP CreateVertexBuffer(UINT n, DWORD u, DWORD fvf, D3DPOOL p, IDirect3DVertexBuffer9 **b, HANDLE *s) override;
    STDMETHODIMP CreateIndexBuffer(UINT n, DWORD u, D3DFORMAT f, D3DPOOL p, IDirect3DIndexBuffer9 **b, HANDLE *s) override;
    STDMETHODIMP CreateRenderTarget(UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE m, DWORD q, BOOL l, IDirect3DSurface9 **s, HANDLE *) override;
    STDMETHODIMP CreateDepthStencilSurface(UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE m, DWORD q, BOOL, IDirect3DSurface9 **s, HANDLE *) override;
    STDMETHODIMP UpdateSurface(IDirect3DSurface9 *s, const RECT *r, IDirect3DSurface9 *d, const POINT *p) override;
    STDMETHODIMP UpdateTexture(IDirect3DBaseTexture9 *s, IDirect3DBaseTexture9 *d) override;
    STDMETHODIMP GetRenderTargetData(IDirect3DSurface9 *s, IDirect3DSurface9 *d) override;
    STDMETHODIMP GetFrontBufferData(UINT, IDirect3DSurface9 *s) override { return chain->GetFrontBufferData(s); }
    STDMETHODIMP StretchRect(IDirect3DSurface9 *s, const RECT *sr, IDirect3DSurface9 *d, const RECT *dr, D3DTEXTUREFILTERTYPE f) override;
    STDMETHODIMP ColorFill(IDirect3DSurface9 *s, const RECT *r, D3DCOLOR c) override;
    STDMETHODIMP CreateOffscreenPlainSurface(UINT w, UINT h, D3DFORMAT f, D3DPOOL p, IDirect3DSurface9 **s, HANDLE *) override;
    STDMETHODIMP SetRenderTarget(DWORD i, IDirect3DSurface9 *s) override { return i > 3 || (!i && !s) ? D3DERR_INVALIDCALL : set_rt(i, static_cast<Surface *>(s)); }
    STDMETHODIMP GetRenderTarget(DWORD i, IDirect3DSurface9 **s) override { if (i > 3 || !s) return D3DERR_INVALIDCALL; *s = rt[i]; if (!rt[i]) return D3DERR_NOTFOUND; rt[i]->AddRef(); return D3D_OK; }
    STDMETHODIMP SetDepthStencilSurface(IDirect3DSurface9 *s) override { return set_ds(static_cast<Surface *>(s)); }
    STDMETHODIMP GetDepthStencilSurface(IDirect3DSurface9 **s) override { if (!s) return D3DERR_INVALIDCALL; *s = ds; if (!ds) return D3DERR_NOTFOUND; ds->AddRef(); return D3D_OK; }
    STDMETHODIMP BeginScene() override { if (scene) return D3DERR_INVALIDCALL; scene = true; return D3D_OK; }
    STDMETHODIMP EndScene() override { if (!scene) return D3DERR_INVALIDCALL; scene = false; return D3D_OK; }
    STDMETHODIMP Clear(DWORD n, const D3DRECT *r, DWORD f, D3DCOLOR c, float z, DWORD s) override;
    STDMETHODIMP SetTransform(D3DTRANSFORMSTATETYPE t, const D3DMATRIX *m) override;
    STDMETHODIMP GetTransform(D3DTRANSFORMSTATETYPE t, D3DMATRIX *m) override { int i = matrix_of(t); if (i < 0) return D3DERR_INVALIDCALL; *m = st.tr[i]; return D3D_OK; }
    STDMETHODIMP MultiplyTransform(D3DTRANSFORMSTATETYPE t, const D3DMATRIX *m) override;
    STDMETHODIMP SetViewport(const D3DVIEWPORT9 *v) override;
    STDMETHODIMP GetViewport(D3DVIEWPORT9 *v) override { *v = st.vp; return D3D_OK; }
    STDMETHODIMP SetMaterial(const D3DMATERIAL9 *m) override;
    STDMETHODIMP GetMaterial(D3DMATERIAL9 *m) override { *m = st.mat; return D3D_OK; }
    STDMETHODIMP SetLight(DWORD i, const D3DLIGHT9 *l) override;
    STDMETHODIMP GetLight(DWORD i, D3DLIGHT9 *l) override { LightOf *o = light_of(st, i, false); if (!o || !o->set) return D3DERR_INVALIDCALL; *l = o->l; return D3D_OK; }
    STDMETHODIMP LightEnable(DWORD i, BOOL on) override;
    STDMETHODIMP GetLightEnable(DWORD i, BOOL *on) override { LightOf *o = light_of(st, i, false); if (!o) return D3DERR_INVALIDCALL; *on = o->on ? 128 : 0; return D3D_OK; }
    STDMETHODIMP SetClipPlane(DWORD i, const float *p) override;
    STDMETHODIMP GetClipPlane(DWORD i, float *p) override { if (i > 5) return D3DERR_INVALIDCALL; memcpy(p, st.clip[i], 16); return D3D_OK; }
    STDMETHODIMP SetRenderState(D3DRENDERSTATETYPE s, DWORD v) override;
    STDMETHODIMP GetRenderState(D3DRENDERSTATETYPE s, DWORD *v) override { if ((unsigned)s > 255) return D3DERR_INVALIDCALL; *v = st.rs[s]; return D3D_OK; }
    STDMETHODIMP CreateStateBlock(D3DSTATEBLOCKTYPE t, IDirect3DStateBlock9 **b) override;
    STDMETHODIMP BeginStateBlock() override { if (rec) return D3DERR_INVALIDCALL; rec = new StateBlock(this); rec->recorded = true; rec->hold(); return D3D_OK; }
    STDMETHODIMP EndStateBlock(IDirect3DStateBlock9 **b) override { if (!rec || !b) return D3DERR_INVALIDCALL; StateBlock *s = rec; rec = NULL; s->AddRef(); s->drop(); *b = s; return D3D_OK; }
    STDMETHODIMP SetClipStatus(const D3DCLIPSTATUS9 *) override { return D3D_OK; }
    STDMETHODIMP GetClipStatus(D3DCLIPSTATUS9 *c) override { c->ClipUnion = 0; c->ClipIntersection = 0xffffffff; return D3D_OK; }
    STDMETHODIMP GetTexture(DWORD s, IDirect3DBaseTexture9 **t) override { int i = sampler_of(s); if (i < 0) return D3DERR_INVALIDCALL; *t = st.tex[i]; if (*t) (*t)->AddRef(); return D3D_OK; }
    STDMETHODIMP SetTexture(DWORD s, IDirect3DBaseTexture9 *t) override;
    STDMETHODIMP GetTextureStageState(DWORD s, D3DTEXTURESTAGESTATETYPE t, DWORD *v) override { if (s > 7 || (unsigned)t > 32) return D3DERR_INVALIDCALL; *v = st.tss[s][t]; return D3D_OK; }
    STDMETHODIMP SetTextureStageState(DWORD s, D3DTEXTURESTAGESTATETYPE t, DWORD v) override;
    STDMETHODIMP GetSamplerState(DWORD s, D3DSAMPLERSTATETYPE t, DWORD *v) override { int i = sampler_of(s); if (i < 0 || (unsigned)t > 13) return D3DERR_INVALIDCALL; *v = st.ss[i][t]; return D3D_OK; }
    STDMETHODIMP SetSamplerState(DWORD s, D3DSAMPLERSTATETYPE t, DWORD v) override;
    STDMETHODIMP ValidateDevice(DWORD *n) override { if (n) *n = 1; return D3D_OK; }
    STDMETHODIMP SetPaletteEntries(UINT, const PALETTEENTRY *) override { return D3D_OK; }
    STDMETHODIMP GetPaletteEntries(UINT, PALETTEENTRY *) override { return D3DERR_INVALIDCALL; }
    STDMETHODIMP SetCurrentTexturePalette(UINT) override { return D3D_OK; }
    STDMETHODIMP GetCurrentTexturePalette(UINT *n) override { *n = 0; return D3D_OK; }
    STDMETHODIMP SetScissorRect(const RECT *r) override;
    STDMETHODIMP GetScissorRect(RECT *r) override { *r = st.sc; return D3D_OK; }
    STDMETHODIMP SetSoftwareVertexProcessing(BOOL b) override { softvp = b; return D3D_OK; }
    STDMETHODIMP_(BOOL) GetSoftwareVertexProcessing() override { return softvp; }
    STDMETHODIMP SetNPatchMode(float n) override { npatch = n; return D3D_OK; }
    STDMETHODIMP_(float) GetNPatchMode() override { return npatch; }
    STDMETHODIMP DrawPrimitive(D3DPRIMITIVETYPE t, UINT s, UINT n) override;
    STDMETHODIMP DrawIndexedPrimitive(D3DPRIMITIVETYPE t, INT b, UINT m, UINT v, UINT s, UINT n) override;
    STDMETHODIMP DrawPrimitiveUP(D3DPRIMITIVETYPE t, UINT n, const void *v, UINT s) override;
    STDMETHODIMP DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE t, UINT m, UINT nv, UINT n, const void *i, D3DFORMAT f, const void *v, UINT s) override;
    STDMETHODIMP ProcessVertices(UINT, UINT, UINT, IDirect3DVertexBuffer9 *, IDirect3DVertexDeclaration9 *, DWORD) override { TODO(); return D3D_OK; }
    STDMETHODIMP CreateVertexDeclaration(const D3DVERTEXELEMENT9 *e, IDirect3DVertexDeclaration9 **d) override;
    STDMETHODIMP SetVertexDeclaration(IDirect3DVertexDeclaration9 *d) override;
    STDMETHODIMP GetVertexDeclaration(IDirect3DVertexDeclaration9 **d) override { *d = st.decl; if (st.decl) st.decl->AddRef(); return D3D_OK; }
    STDMETHODIMP SetFVF(DWORD f) override;
    STDMETHODIMP GetFVF(DWORD *f) override { *f = st.fvf; return D3D_OK; }
    STDMETHODIMP CreateVertexShader(const DWORD *c, IDirect3DVertexShader9 **s) override;
    STDMETHODIMP SetVertexShader(IDirect3DVertexShader9 *s) override;
    STDMETHODIMP GetVertexShader(IDirect3DVertexShader9 **s) override { *s = st.vs; if (st.vs) st.vs->AddRef(); return D3D_OK; }
    STDMETHODIMP SetVertexShaderConstantF(UINT i, const float *v, UINT n) override;
    STDMETHODIMP GetVertexShaderConstantF(UINT i, float *v, UINT n) override { if (i >= 256 || n > 256 - i || !v) return D3DERR_INVALIDCALL; memcpy(v, st.vsf[i], n * 16); return D3D_OK; }
    STDMETHODIMP SetVertexShaderConstantI(UINT i, const int *v, UINT n) override;
    STDMETHODIMP GetVertexShaderConstantI(UINT i, int *v, UINT n) override { if (i >= 16 || n > 16 - i || !v) return D3DERR_INVALIDCALL; memcpy(v, st.vsi[i], n * 16); return D3D_OK; }
    STDMETHODIMP SetVertexShaderConstantB(UINT i, const BOOL *v, UINT n) override;
    STDMETHODIMP GetVertexShaderConstantB(UINT i, BOOL *v, UINT n) override { if (i >= 16 || n > 16 - i || !v) return D3DERR_INVALIDCALL; memcpy(v, st.vsb + i, n * 4); return D3D_OK; }
    STDMETHODIMP SetStreamSource(UINT i, IDirect3DVertexBuffer9 *b, UINT o, UINT s) override;
    STDMETHODIMP GetStreamSource(UINT i, IDirect3DVertexBuffer9 **b, UINT *o, UINT *s) override { if (i > 15) return D3DERR_INVALIDCALL; *b = st.stream[i].vb; if (*b) (*b)->AddRef(); if (o) *o = st.stream[i].offset; if (s) *s = st.stream[i].stride; return D3D_OK; }
    STDMETHODIMP SetStreamSourceFreq(UINT i, UINT f) override;
    STDMETHODIMP GetStreamSourceFreq(UINT i, UINT *f) override { if (i > 15) return D3DERR_INVALIDCALL; *f = st.stream[i].freq; return D3D_OK; }
    STDMETHODIMP SetIndices(IDirect3DIndexBuffer9 *b) override;
    STDMETHODIMP GetIndices(IDirect3DIndexBuffer9 **b) override { *b = st.ib; if (st.ib) st.ib->AddRef(); return D3D_OK; }
    STDMETHODIMP CreatePixelShader(const DWORD *c, IDirect3DPixelShader9 **s) override;
    STDMETHODIMP SetPixelShader(IDirect3DPixelShader9 *s) override;
    STDMETHODIMP GetPixelShader(IDirect3DPixelShader9 **s) override { *s = st.ps; if (st.ps) st.ps->AddRef(); return D3D_OK; }
    STDMETHODIMP SetPixelShaderConstantF(UINT i, const float *v, UINT n) override;
    STDMETHODIMP GetPixelShaderConstantF(UINT i, float *v, UINT n) override { if (i >= 224 || n > 224 - i || !v) return D3DERR_INVALIDCALL; memcpy(v, st.psf[i], n * 16); return D3D_OK; }
    STDMETHODIMP SetPixelShaderConstantI(UINT i, const int *v, UINT n) override;
    STDMETHODIMP GetPixelShaderConstantI(UINT i, int *v, UINT n) override { if (i >= 16 || n > 16 - i || !v) return D3DERR_INVALIDCALL; memcpy(v, st.psi[i], n * 16); return D3D_OK; }
    STDMETHODIMP SetPixelShaderConstantB(UINT i, const BOOL *v, UINT n) override;
    STDMETHODIMP GetPixelShaderConstantB(UINT i, BOOL *v, UINT n) override { if (i >= 16 || n > 16 - i || !v) return D3DERR_INVALIDCALL; memcpy(v, st.psb + i, n * 4); return D3D_OK; }
    STDMETHODIMP DrawRectPatch(UINT, const float *, const D3DRECTPATCH_INFO *) override { TODO(); return D3D_OK; }
    STDMETHODIMP DrawTriPatch(UINT, const float *, const D3DTRIPATCH_INFO *) override { TODO(); return D3D_OK; }
    STDMETHODIMP DeletePatch(UINT) override { return D3D_OK; }
    STDMETHODIMP CreateQuery(D3DQUERYTYPE t, IDirect3DQuery9 **q) override;
    STDMETHODIMP SetConvolutionMonoKernel(UINT, UINT, float *, float *) override { return D3D_OK; }
    STDMETHODIMP ComposeRects(IDirect3DSurface9 *, IDirect3DSurface9 *, IDirect3DVertexBuffer9 *, UINT, IDirect3DVertexBuffer9 *, D3DCOMPOSERECTSOP, int, int) override { return D3DERR_INVALIDCALL; }
    STDMETHODIMP PresentEx(const RECT *s, const RECT *d, HWND w, const RGNDATA *r, DWORD f) override { return chain->Present(s, d, w, r, f); }
    STDMETHODIMP GetGPUThreadPriority(INT *p) override { *p = 0; return D3D_OK; }
    STDMETHODIMP SetGPUThreadPriority(INT) override { return D3D_OK; }
    STDMETHODIMP WaitForVBlank(UINT) override { Sleep(8); return D3D_OK; }
    STDMETHODIMP CheckResourceResidency(IDirect3DResource9 **, UINT32) override { return D3D_OK; }
    STDMETHODIMP SetMaximumFrameLatency(UINT n) override { latency = n ? (n > 3 ? 3 : n) : 2; return D3D_OK; }
    STDMETHODIMP GetMaximumFrameLatency(UINT *n) override { *n = latency; return D3D_OK; }
    STDMETHODIMP CheckDeviceState(HWND) override { return D3D_OK; }
    STDMETHODIMP CreateRenderTargetEx(UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE m, DWORD q, BOOL l, IDirect3DSurface9 **s, HANDLE *x, DWORD) override { return CreateRenderTarget(w, h, f, m, q, l, s, x); }
    STDMETHODIMP CreateOffscreenPlainSurfaceEx(UINT w, UINT h, D3DFORMAT f, D3DPOOL p, IDirect3DSurface9 **s, HANDLE *x, DWORD) override { return CreateOffscreenPlainSurface(w, h, f, p, s, x); }
    STDMETHODIMP CreateDepthStencilSurfaceEx(UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE m, DWORD q, BOOL l, IDirect3DSurface9 **s, HANDLE *x, DWORD) override { return CreateDepthStencilSurface(w, h, f, m, q, l, s, x); }
    STDMETHODIMP ResetEx(D3DPRESENT_PARAMETERS *p, D3DDISPLAYMODEEX *) override { return Reset(p); }
    STDMETHODIMP GetDisplayModeEx(UINT, D3DDISPLAYMODEEX *m, D3DDISPLAYROTATION *r) override { return d3d->GetAdapterDisplayModeEx(0, m, r); }
};
struct Lock { Device *d; explicit Lock(Device *x) : d(x->many ? x : NULL) { if (d) EnterCriticalSection(&d->cs); } ~Lock() { if (d) LeaveCriticalSection(&d->cs); } };

/* ---------- objects: holding and letting go ---------- */
ULONG Object::take() { LONG r = InterlockedIncrement(&ref); if (r == 1) { hold(); dev->AddRef(); } return r; }
ULONG Object::give() { LONG o = ref, r; do { if (o <= 0) return 0; r = o; } while ((o = InterlockedCompareExchange(&ref, r - 1, r)) != r); r--; if (!r) { Device *d = dev; { Lock l(d); drop(); } d->Release(); } return r < 0 ? 0 : r; }
Object::~Object()
{
    while (priv) { Priv *n = priv->next; if (priv->flags & D3DSPD_IUNKNOWN) (*(IUnknown **)priv->data)->Release(); free(priv); priv = n; }
    if (handle) dev->free_handle(handle);
}
HRESULT Object::priv_free(REFGUID id)
{
    for (Priv **p = &priv; *p; p = &(*p)->next) if (IsEqualGUID((*p)->id, id)) { Priv *o = *p; *p = o->next; if (o->flags & D3DSPD_IUNKNOWN) (*(IUnknown **)o->data)->Release(); free(o); return D3D_OK; }
    return D3DERR_NOTFOUND;
}
HRESULT Object::priv_set(REFGUID id, const void *p, DWORD n, DWORD flags)
{
    const void *it = p; if (flags & D3DSPD_IUNKNOWN) { if (n != sizeof(IUnknown *)) return D3DERR_INVALIDCALL; ((IUnknown *)it)->AddRef(); p = &it; }
    priv_free(id); Priv *o = (Priv *)malloc(sizeof *o + n); o->id = id; o->flags = flags; o->size = n; memcpy(o->data, p, n); o->next = priv; priv = o; return D3D_OK;
}
HRESULT Object::priv_get(REFGUID id, void *p, DWORD *n)
{
    for (Priv *o = priv; o; o = o->next) if (IsEqualGUID(o->id, id)) {
        DWORD have = *n; *n = o->size; if (!p) return D3D_OK; if (have < o->size) return D3DERR_MOREDATA;
        if (o->flags & D3DSPD_IUNKNOWN) (*(IUnknown **)o->data)->AddRef(); memcpy(p, o->data, o->size); return D3D_OK;
    }
    return D3DERR_NOTFOUND;
}
static HRESULT is_one_of(void *self, REFIID r, void **o, std::initializer_list<const IID *> l)
{
    if (!o) return E_POINTER;
    for (const IID *i : l) if (IsEqualGUID(*i, r)) { *o = self; ((IUnknown *)self)->AddRef(); return S_OK; }
    *o = NULL; return E_NOINTERFACE;
}
#define GET_DEVICE(T) template<> HRESULT STDMETHODCALLTYPE T::GetDevice(IDirect3DDevice9 **p) { if (!p) return D3DERR_INVALIDCALL; *p = dev; dev->AddRef(); return D3D_OK; }
#define GET_DEVICE0(T) HRESULT STDMETHODCALLTYPE T::GetDevice(IDirect3DDevice9 **p) { if (!p) return D3DERR_INVALIDCALL; *p = dev; dev->AddRef(); return D3D_OK; }
GET_DEVICE(Tex<IDirect3DTexture9>) GET_DEVICE(Tex<IDirect3DCubeTexture9>) GET_DEVICE(Tex<IDirect3DVolumeTexture9>) GET_DEVICE(VShader) GET_DEVICE(PShader)
GET_DEVICE0(Surface) GET_DEVICE0(Volume) GET_DEVICE0(VBuf) GET_DEVICE0(IBuf) GET_DEVICE0(Decl) GET_DEVICE0(Query) GET_DEVICE0(StateBlock) GET_DEVICE0(SwapChain)

/* ---------- the stream to the app ---------- */
#define STREAM_WORDS 16384
void Device::send(const void *data, uint32_t row, uint32_t rows, uint32_t slices, uint32_t pitch, uint32_t slice_pitch, uint32_t *result)
{
    X3DCall c; c.device = id; c.words = cur - buf; c.stream = (uintptr_t)buf; c.data = (uintptr_t)data; c.row = row; c.rows = rows; c.slices = slices; c.pitch = pitch; c.slice_pitch = slice_pitch; c.id = 0;
    c.result[0] = c.result[1] = 0; host(X3D_SUBMIT, &c); cur = buf;
    while (c.result[1] > 400) { Sleep(1); c.result[1] = 0; host(X3D_STATE, &c); }       /* the app is far behind: wait, so that its memory does not run full */
    if (result) memcpy(result, c.result, sizeof c.result);
}
void Device::read(uint32_t h, unsigned part, const D3DBOX &b, void *to, unsigned row, unsigned rows, unsigned pitch, unsigned slice_pitch)
{
    uint32_t q = next_question++, *p = cmd(X3D_C_READ, 9); p[0] = h; p[1] = part; p[2] = b.Left; p[3] = b.Top; p[4] = b.Front; p[5] = b.Right - b.Left; p[6] = b.Bottom - b.Top; p[7] = b.Back - b.Front; p[8] = q; flush();
    X3DCall c; memset(&c, 0, sizeof c); c.device = id; c.id = q; c.data = (uintptr_t)to; c.row = row; c.rows = rows; c.slices = b.Back - b.Front; c.pitch = pitch; c.slice_pitch = slice_pitch;
    for (int i = 0; i < 20000; i++) { c.result[0] = 1; host(X3D_READ, &c); if (c.result[0]) break; Sleep(i > 20); }
}
void Device::pull_new_textures()
{
    for (uint32_t m = tex_new; m; m &= m - 1) { unsigned i = __builtin_ctz(m); if (st.tex[i]) tex_of(st.tex[i])->pic.upload_new(); }
    tex_new = 0;
}

/* ---------- the memory of textures ---------- */
void Pic::init(Device *dv, unsigned k, unsigned W, unsigned H, unsigned D, unsigned L, DWORD u, D3DFORMAT f, D3DPOOL p)
{
    unsigned most = 1, off = 0; memset(this, 0, sizeof *this); dev = dv; kind = k; w = W; h = H; d = D; usage = u; fmt = f; pool = p; faces = k == 1 ? 6 : 1;
    for (unsigned m = W > H ? W : H, x = k == 2 && D > m ? D : m; x > 1; x >>= 1) most++;
    levels = !L || L > most ? most : L; if (levels > 15) levels = 15; fmt_size(f, &bytes, &bw, &bh); autogen = u & D3DUSAGE_AUTOGENMIPMAP; if (autogen) levels = most > 15 ? 15 : most;
    for (unsigned i = 0; i < levels; i++) {
        Level &l = lv[i]; l.w = W >> i ? W >> i : 1; l.h = H >> i ? H >> i : 1; l.d = k == 2 && D >> i ? D >> i : 1;
        l.pitch = ((l.w + bw - 1) / bw * bytes + 3) & ~3; l.slice = l.pitch * ((l.h + bh - 1) / bh); l.offset = off; off += l.slice * l.d;
    }
    face_size = (off + 31) & ~31; box = (D3DBOX *)calloc(faces * levels, sizeof *box); if (p != D3DPOOL_DEFAULT) all_new(); evicted = dv->evictions;
}
void Pic::end() { if (handle) { dev->vram -= face_size * faces; dev->free_handle(handle); handle = 0; } if (mem && !theirs) _aligned_free(mem); free(box); mem = NULL; box = NULL; }
void Pic::need() { if (!mem) { size_t n = (size_t)faces * face_size; mem = (char *)_aligned_malloc(n + 64, 64); if (!mem) { say("no memory for a texture of %u bytes", (unsigned)n); abort(); } memset(mem, 0, n); } }
void Pic::touch(unsigned face, unsigned level, const D3DBOX *b)
{
    const Level &l = lv[level]; D3DBOX n = { 0, 0, l.w, l.h, 0, l.d }, &o = dirty(face, level);
    if (b) {
        n = *b; if (n.Right > l.w) n.Right = l.w; if (n.Bottom > l.h) n.Bottom = l.h; if (n.Back > l.d) n.Back = l.d; if (n.Left >= n.Right || n.Top >= n.Bottom || n.Front >= n.Back) return;
        n.Left -= n.Left % bw; n.Top -= n.Top % bh; n.Right = (n.Right + bw - 1) / bw * bw; n.Bottom = (n.Bottom + bh - 1) / bh * bh; if (n.Right > l.w) n.Right = l.w; if (n.Bottom > l.h) n.Bottom = l.h;
    }
    if (o.Right) {
        if (o.Left < n.Left) n.Left = o.Left; if (o.Top < n.Top) n.Top = o.Top; if (o.Front < n.Front) n.Front = o.Front;
        if (o.Right > n.Right) n.Right = o.Right; if (o.Bottom > n.Bottom) n.Bottom = o.Bottom; if (o.Back > n.Back) n.Back = o.Back;
    }
    o = n;
}
void Pic::fetch(unsigned face, unsigned level)
{
    const Level &l = lv[level]; D3DBOX b = { 0, 0, l.w, l.h, 0, l.d };
    need(); dev->read(handle, level | face << 4, b, at(face, level, 0, 0, 0), (l.w + bw - 1) / bw * bytes, (l.h + bh - 1) / bh, l.pitch, l.slice); stale[face] &= ~(1 << level); dev->in_use(this, face, level);
}
HRESULT Pic::lock(unsigned face, unsigned level, void **bits, INT *pitch, INT *slice, const D3DBOX *b, DWORD flags)
{
    if (open[face] >> level & 1) return D3DERR_INVALIDCALL; if (!lockable) { *bits = NULL; *pitch = 0; return D3DERR_INVALIDCALL; }
    const Level &l = lv[level]; need();
    if (stale[face] >> level & 1) { if (flags & D3DLOCK_DISCARD) stale[face] &= ~(1 << level); else fetch(face, level); }
    if (b && (b->Left >= b->Right || b->Top >= b->Bottom || b->Front >= b->Back || b->Right > l.w || b->Bottom > l.h || b->Back > l.d)) { if (pool == D3DPOOL_DEFAULT) return D3DERR_INVALIDCALL; if (b->Left >= l.w || b->Top >= l.h || b->Front >= l.d) b = NULL; }       /* old programs give strange parts */
    *bits = b ? at(face, level, b->Left, b->Top, b->Front) : at(face, level, 0, 0, 0); *pitch = l.pitch; if (slice) *slice = l.slice;
    if (!(flags & D3DLOCK_READONLY) && (pool == D3DPOOL_DEFAULT || !(flags & D3DLOCK_NO_DIRTY_UPDATE))) { if (level || pool == D3DPOOL_DEFAULT) touch(face, level, b); else for (unsigned i = 0; i < levels; i++) { D3DBOX c; if (b) { unsigned m = (1u << i) - 1; c.Left = b->Left >> i; c.Top = b->Top >> i; c.Front = b->Front >> i; c.Right = (b->Right + m) >> i; c.Bottom = (b->Bottom + m) >> i; c.Back = (b->Back + m) >> i; } touch(face, i, b ? &c : NULL); } }
    locks++; open[face] |= 1 << level; return D3D_OK;
}
HRESULT Pic::unlock(unsigned face, unsigned level)
{
    Lock g(dev); if (!(open[face] >> level & 1)) return kind == 3 ? D3DERR_INVALIDCALL : D3D_OK;
    locks--; open[face] &= ~(1 << level); if (pool == D3DPOOL_DEFAULT) { D3DBOX &b = dirty(face, level); if (b.Right) { upload(face, level, b); b.Right = 0; if (autogen && !level) dev->cmd1(X3D_C_MIPS, handle); } }
    else if (pool == D3DPOOL_MANAGED) dev->tex_new |= bound;
    return D3D_OK;
}
void Pic::upload(unsigned face, unsigned level, const D3DBOX &b)
{
    const Level &l = lv[level]; unsigned row = ((b.Right + bw - 1) / bw - b.Left / bw) * bytes, rows = (b.Bottom + bh - 1) / bh - b.Top / bh, slices = b.Back - b.Front, n = row * rows * slices, *p; const char *s = at(face, level, b.Left, b.Top, b.Front);
    p = n <= 1024 ? dev->cmd(X3D_C_PUT_TEXTURE, 9 + (n + 3) / 4) : dev->far_cmd(X3D_C_PUT_TEXTURE, 9);
    p[0] = handle; p[1] = level | face << 4; p[2] = b.Left; p[3] = b.Top; p[4] = b.Front; p[5] = b.Right - b.Left; p[6] = b.Bottom - b.Top; p[7] = slices; p[8] = row;
    if (n > 1024) { dev->send(s, row, rows, slices, l.pitch, l.slice); return; }
    char *o = (char *)(p + 9); for (unsigned z = 0; z < slices; z++) for (unsigned y = 0; y < rows; y++, o += row) memcpy(o, s + z * l.slice + y * l.pitch, row);
}
void Pic::upload_new()
{
    if (!box || pool != D3DPOOL_MANAGED || locks || !mem) return;
    bool any = false; if (evicted != dev->evictions) { evicted = dev->evictions; all_new(); }
    for (unsigned f = 0; f < faces; f++) for (unsigned i = 0; i < levels; i++) { D3DBOX &b = dirty(f, i); if (b.Right) { if (!(autogen && i)) upload(f, i, b); b.Right = 0; any = true; } }
    if (any && autogen) dev->cmd1(X3D_C_MIPS, handle);
}

/* ---------- surfaces, volumes, textures ---------- */
Surface::~Surface() { if (dc) { SelectObject(dc, dib_old); DeleteDC(dc); DeleteObject(dib); } if (pic == &single) single.end(); }
STDMETHODIMP Surface::QueryInterface(REFIID r, void **o) { return is_one_of((IDirect3DSurface9 *)this, r, o, { &IID_IUnknown, &IID_IDirect3DResource9, &IID_IDirect3DSurface9 }); }
STDMETHODIMP Surface::GetContainer(REFIID r, void **o) { if (container) return container->QueryInterface(r, o); return dev->QueryInterface(r, o); }
STDMETHODIMP Surface::GetDesc(D3DSURFACE_DESC *d)
{
    if (!d) return D3DERR_INVALIDCALL;
    d->Format = pic->fmt; d->Type = D3DRTYPE_SURFACE; d->Usage = pic->usage; d->Pool = pic->pool; d->MultiSampleType = pic->ms; d->MultiSampleQuality = pic->msq; d->Width = pic->lv[level].w; d->Height = pic->lv[level].h; return D3D_OK;
}
STDMETHODIMP Surface::LockRect(D3DLOCKED_RECT *l, const RECT *r, DWORD f)
{
    Lock g(dev); if (!l) return D3DERR_INVALIDCALL;
    D3DBOX b; if (r) { b.Left = r->left < 0 ? 0 : r->left; b.Top = r->top < 0 ? 0 : r->top; b.Right = r->right; b.Bottom = r->bottom; b.Front = 0; b.Back = 1; }
    return pic->lock(face, level, &l->pBits, &l->Pitch, NULL, r ? &b : NULL, f);
}
STDMETHODIMP Surface::UnlockRect() { return pic->unlock(face, level); }
STDMETHODIMP Surface::GetDC(HDC *out)
{
    Lock g(dev); struct { BITMAPINFOHEADER h; DWORD m[3]; } i; const Level &l = pic->lv[level]; bool ok = true;
    if (!out || dc) return D3DERR_INVALIDCALL;
    memset(&i, 0, sizeof i); i.h.biSize = sizeof i.h; i.h.biWidth = l.w; i.h.biHeight = -(LONG)l.h; i.h.biPlanes = 1; i.h.biBitCount = pic->bytes * 8; i.h.biCompression = BI_RGB;
    switch ((DWORD)pic->fmt) {
    case D3DFMT_R5G6B5: i.h.biCompression = BI_BITFIELDS; i.m[0] = 0xf800; i.m[1] = 0x7e0; i.m[2] = 0x1f; break;
    case D3DFMT_X1R5G5B5: case D3DFMT_A1R5G5B5: case D3DFMT_R8G8B8: case D3DFMT_X8R8G8B8: case D3DFMT_A8R8G8B8: break;
    default: ok = false;
    }
    if (!ok || !pic->lockable) return D3DERR_INVALIDCALL;
    void *bits; INT pitch; HRESULT hr = pic->lock(face, level, &bits, &pitch, NULL, NULL, 0); if (FAILED(hr)) return hr;
    dc = CreateCompatibleDC(NULL); dib = CreateDIBSection(dc, (BITMAPINFO *)&i, DIB_RGB_COLORS, &dib_bits, NULL, 0); dib_old = (HBITMAP)SelectObject(dc, dib);
    unsigned dp = (l.w * pic->bytes + 3) & ~3; for (unsigned y = 0; y < l.h; y++) memcpy((char *)dib_bits + y * dp, (char *)bits + y * pitch, l.w * pic->bytes);
    *out = dc; return D3D_OK;
}
STDMETHODIMP Surface::ReleaseDC(HDC h)
{
    Lock g(dev); const Level &l = pic->lv[level]; if (!dc || h != dc) return D3DERR_INVALIDCALL;
    GdiFlush(); unsigned dp = (l.w * pic->bytes + 3) & ~3; for (unsigned y = 0; y < l.h; y++) memcpy(pic->at(face, level, 0, y, 0), (char *)dib_bits + y * dp, l.w * pic->bytes);
    SelectObject(dc, dib_old); DeleteDC(dc); DeleteObject(dib); dc = NULL; return pic->unlock(face, level);
}
STDMETHODIMP Volume::QueryInterface(REFIID r, void **o) { return is_one_of((IDirect3DVolume9 *)this, r, o, { &IID_IUnknown, &IID_IDirect3DVolume9 }); }
STDMETHODIMP Volume::GetDesc(D3DVOLUME_DESC *d) { d->Format = pic->fmt; d->Type = D3DRTYPE_VOLUME; d->Usage = pic->usage; d->Pool = pic->pool; d->Width = pic->lv[level].w; d->Height = pic->lv[level].h; d->Depth = pic->lv[level].d; return D3D_OK; }
STDMETHODIMP Volume::LockBox(D3DLOCKED_BOX *l, const D3DBOX *b, DWORD f) { Lock g(dev); return pic->lock(0, level, &l->pBits, &l->RowPitch, &l->SlicePitch, b, f); }
TexObject::~TexObject() { if (part) { for (unsigned i = 0; i < pic.faces * pic.levels; i++) delete part[i]; free(part); } pic.end(); }
Surface *TexObject::surface(unsigned face, unsigned level, IUnknown *me)
{
    if (!part) part = (Object **)calloc(pic.faces * pic.levels, sizeof *part);
    Object *&o = part[face * pic.levels + level]; if (!o) o = new Surface(dev, &pic, face, level, this, me); return static_cast<Surface *>(o);
}
Volume *TexVolume::volume(unsigned l)
{
    if (!part) part = (Object **)calloc(pic.levels, sizeof *part);
    if (!part[l]) part[l] = new Volume(dev, &pic, l, this, (IDirect3DVolumeTexture9 *)this); return static_cast<Volume *>(part[l]);
}
template<class I> DWORD STDMETHODCALLTYPE Tex<I>::SetLOD(DWORD n) { Lock g(dev); DWORD o = pic.lod; if (pic.pool != D3DPOOL_MANAGED) return 0; pic.lod = n < GetLevelCount() ? n : GetLevelCount() - 1; if (pic.lod != o) dev->cmd2(X3D_C_LOD, pic.handle, pic.lod); return o; }
template<class I> void STDMETHODCALLTYPE Tex<I>::GenerateMipSubLevels() { Lock g(dev); if (pic.autogen) { pic.upload_new(); dev->cmd1(X3D_C_MIPS, pic.handle); } }
static void dirty_all(Pic &p, unsigned face, const RECT *r)     /* level 0 changed in this part, and the smaller ones with it */
{
    for (unsigned i = 0; i < p.levels; i++) { D3DBOX b; if (r) { b.Left = (r->left < 0 ? 0 : r->left) >> i; b.Top = (r->top < 0 ? 0 : r->top) >> i; b.Right = (r->right + (1 << i) - 1) >> i; b.Bottom = (r->bottom + (1 << i) - 1) >> i; b.Front = 0; b.Back = 1; } p.touch(face, i, r ? &b : NULL); }
    if (p.pool == D3DPOOL_MANAGED) p.dev->tex_new |= p.bound;
}
static bool part_ok(const Pic &p, const RECT *r) { return !r || (r->left >= 0 && r->top >= 0 && r->left < r->right && r->top < r->bottom && r->right <= (LONG)p.w && r->bottom <= (LONG)p.h); }
STDMETHODIMP Tex2D::AddDirtyRect(const RECT *r) { Lock g(dev); if (!part_ok(pic, r)) return D3DERR_INVALIDCALL; dirty_all(pic, 0, r); return D3D_OK; }
STDMETHODIMP TexCube::AddDirtyRect(D3DCUBEMAP_FACES c, const RECT *r) { Lock g(dev); if ((unsigned)c > 5 || !part_ok(pic, r)) return D3DERR_INVALIDCALL; dirty_all(pic, c, r); return D3D_OK; }
STDMETHODIMP TexVolume::AddDirtyBox(const D3DBOX *b)
{
    Lock g(dev); if (b && (b->Left >= b->Right || b->Top >= b->Bottom || b->Front >= b->Back || b->Right > pic.w || b->Bottom > pic.h || b->Back > pic.d)) return D3DERR_INVALIDCALL;
    for (unsigned i = 0; i < pic.levels; i++) { D3DBOX c; if (b) { unsigned m = (1u << i) - 1; c.Left = b->Left >> i; c.Top = b->Top >> i; c.Front = b->Front >> i; c.Right = (b->Right + m) >> i; c.Bottom = (b->Bottom + m) >> i; c.Back = (b->Back + m) >> i; } pic.touch(0, i, b ? &c : NULL); }
    if (pic.pool == D3DPOOL_MANAGED) dev->tex_new |= pic.bound; return D3D_OK;
}

/* ---------- buffers and questions ---------- */
BufObject::~BufObject() { if (locks) dev->open_bufs--; if (mem) _aligned_free(mem); }
HRESULT BufObject::lock(UINT o, UINT n, void **p, DWORD f)
{
    Lock g(dev); if (!p) return D3DERR_INVALIDCALL; if (!mem) { mem = (char *)_aligned_malloc(size + 64, 64); if (!mem) return E_OUTOFMEMORY; memset(mem, 0, size + 64); }
    if (o >= size) o = 0; if (!n || n > size - o) n = size - o;
    *p = mem + o;
    if (!(f & D3DLOCK_READONLY)) {
        if (usage & D3DUSAGE_DYNAMIC) { if ((f & D3DLOCK_DISCARD) && !(f & D3DLOCK_NOOVERWRITE)) { how = 1; lo = ~0u; hi = 0; } else if (f & D3DLOCK_NOOVERWRITE) how = how ? how : 2; else { how = 1; lo = 0; hi = size; } }
        if (o < lo) lo = o; if (o + n > hi) hi = o + n;
    }
    if (!locks++) dev->open_bufs++; return D3D_OK;
}
/* A part of a buffer that is still open, because something is drawn with it already */
void BufObject::push(unsigned from, unsigned to)
{
    if (!locks || lo >= hi) return; if (from < lo) from = lo; if (to > hi) to = hi; if (from >= to) return; from &= ~3u; to = (to + 3) & ~3u; unsigned n = to - from, *p = n <= 1024 ? dev->cmd(X3D_C_PUT_BUFFER, 4 + n / 4) : dev->far_cmd(X3D_C_PUT_BUFFER, 4);
    p[0] = handle; p[1] = from; p[2] = n; p[3] = how == 1; if (how == 1) how = 2; if (n <= 1024) memcpy(p + 4, mem + from, n); else dev->send(mem + from, n, 1, 1, n, n);
}
HRESULT BufObject::unlock()
{
    Lock g(dev); if (!locks) return D3D_OK; if (--locks) return D3D_OK; dev->open_bufs--;
    if (lo < hi) {
        lo &= ~3u; hi = (hi + 3) & ~3u; unsigned n = hi - lo, *p = n <= 1024 ? dev->cmd(X3D_C_PUT_BUFFER, 4 + n / 4) : dev->far_cmd(X3D_C_PUT_BUFFER, 4); p[0] = handle; p[1] = lo; p[2] = n; p[3] = how == 1;
        if (n <= 1024) memcpy(p + 4, mem + lo, n); else dev->send(mem + lo, n, 1, 1, n, n);
        lo = ~0u; hi = 0; how = 0;
    }
    return D3D_OK;
}
STDMETHODIMP Query::Issue(DWORD f)
{
    Lock g(dev); if (f == D3DISSUE_BEGIN) { dev->cmd2(X3D_C_QUERY_BEGIN, handle, 0); begun = true; asked = false; return D3D_OK; }
    id = dev->next_question++; dev->cmd2(X3D_C_QUERY_END, handle, id); asked = true; known = false; begun = false; return D3D_OK;
}
STDMETHODIMP Query::GetData(void *p, DWORD n, DWORD f)
{
    Lock g(dev); if (!asked) { if (p && n) memset(p, 0, n); return begun ? S_FALSE : S_OK; }
    if (!known) {
        X3DCall c; if (dev->cur != dev->buf) dev->flush(); memset(&c, 0, sizeof c); c.device = dev->id; c.id = id; c.result[0] = 1; host(X3D_QUERY, &c); if (!c.result[0]) return S_FALSE;
        known = true; value = c.result[1] | (uint64_t)c.result[2] << 32; if (type == D3DQUERYTYPE_EVENT) value = 1;
    }
    if (p && n) memcpy(p, &value, n < 8 ? n : 8); return S_OK;
}

/* ---------- the device: states ---------- */
#define G Lock lock_(this)
#define BAD return D3DERR_INVALIDCALL
STDMETHODIMP Device::SetRenderState(D3DRENDERSTATETYPE s, DWORD v)
{
    G; if ((unsigned)s > 255) return D3D_OK;
    if (rec) { rec->st.rs[s] = v; rec->m.rs.set(s); return D3D_OK; }
    if (st.rs[s] != v) { st.rs[s] = v; cmd2(X3D_C_RS, s, v); } return D3D_OK;
}
STDMETHODIMP Device::SetSamplerState(DWORD n, D3DSAMPLERSTATETYPE t, DWORD v)
{
    G; int i = sampler_of(n); if (i < 0 || (unsigned)t > 13) return D3D_OK;
    if (rec) { rec->st.ss[i][t] = v; rec->m.ss[i] |= 1u << t; return D3D_OK; }
    if (st.ss[i][t] != v) { st.ss[i][t] = v; cmd3(X3D_C_SS, i, t, v); } return D3D_OK;
}
STDMETHODIMP Device::SetTextureStageState(DWORD n, D3DTEXTURESTAGESTATETYPE t, DWORD v)
{
    G; if (n > 7 || (unsigned)t > 32) return D3D_OK;
    if (rec) { rec->st.tss[n][t] = v; rec->m.tss[n] |= 1ull << t; return D3D_OK; }
    if (st.tss[n][t] != v) { st.tss[n][t] = v; cmd3(X3D_C_TSS, n, t, v); } return D3D_OK;
}
static void slot_texture(IDirect3DBaseTexture9 *&slot, IDirect3DBaseTexture9 *t) { if (t) tex_of(t)->hold(); IDirect3DBaseTexture9 *o = slot; slot = t; if (o) tex_of(o)->drop(); }
STDMETHODIMP Device::SetTexture(DWORD s, IDirect3DBaseTexture9 *t)
{
    G; int i = sampler_of(s); if (i < 0) return D3D_OK; if (t && tex_of(t)->pic.pool == D3DPOOL_SCRATCH) BAD;
    if (rec) { slot_texture(rec->st.tex[i], t); rec->m.tex |= 1u << i; return D3D_OK; }
    if (st.tex[i] == t) return D3D_OK;
    if (st.tex[i]) tex_of(st.tex[i])->pic.bound &= ~(1u << i);
    uint32_t h = 0; if (t) { Pic &p = tex_of(t)->pic; p.bound |= 1u << i; h = p.handle; if (p.pool == D3DPOOL_MANAGED) tex_new |= 1u << i; }
    cmd2(X3D_C_TEXTURE, i, h); slot_texture(st.tex[i], t); return D3D_OK;
}
STDMETHODIMP Device::SetStreamSource(UINT i, IDirect3DVertexBuffer9 *b, UINT o, UINT s)
{
    G; if (i > 15) BAD; VBuf *v = static_cast<VBuf *>(b); State &t = rec ? rec->st : st; if (!b && !rec) { o = t.stream[i].offset; s = t.stream[i].stride; }
    if (rec) rec->m.stream |= 1u << i; else { if (t.stream[i].vb == v && t.stream[i].offset == o && t.stream[i].stride == s) return D3D_OK; uint32_t *p = cmd(X3D_C_STREAM, 4); p[0] = i; p[1] = v ? v->handle : 0; p[2] = o; p[3] = s; }
    put(t.stream[i].vb, v); t.stream[i].offset = o; t.stream[i].stride = s; return D3D_OK;
}
STDMETHODIMP Device::SetStreamSourceFreq(UINT i, UINT f)
{
    G; if (i > 15) BAD; if ((f & D3DSTREAMSOURCE_INSTANCEDATA) && (!i || (f & D3DSTREAMSOURCE_INDEXEDDATA))) BAD; if (!f) BAD; if (rec) { rec->st.stream[i].freq = f; rec->m.freq |= 1u << i; return D3D_OK; }
    if (st.stream[i].freq != f) { st.stream[i].freq = f; cmd2(X3D_C_FREQ, i, f); } return D3D_OK;
}
STDMETHODIMP Device::SetIndices(IDirect3DIndexBuffer9 *b)
{
    G; IBuf *v = static_cast<IBuf *>(b); if (rec) { put(rec->st.ib, v); rec->m.ib = true; return D3D_OK; }
    if (st.ib != v) { cmd1(X3D_C_INDICES, v ? v->handle : 0); put(st.ib, v); } return D3D_OK;
}
STDMETHODIMP Device::SetVertexDeclaration(IDirect3DVertexDeclaration9 *d)
{
    G; Decl *v = static_cast<Decl *>(d); State &t = rec ? rec->st : st;
    if (rec) rec->m.decl = true; else if (st.decl != v) cmd1(X3D_C_DECL, v ? v->handle : 0);
    put(t.decl, v); t.fvf = v ? v->fvf : 0; return D3D_OK;
}
STDMETHODIMP Device::SetVertexShader(IDirect3DVertexShader9 *s)
{
    G; VShader *v = static_cast<VShader *>(s); if (rec) { put(rec->st.vs, v); rec->m.vs = true; return D3D_OK; }
    if (st.vs != v) { cmd1(X3D_C_VS, v ? v->handle : 0); put(st.vs, v); } return D3D_OK;
}
STDMETHODIMP Device::SetPixelShader(IDirect3DPixelShader9 *s)
{
    G; PShader *v = static_cast<PShader *>(s); if (rec) { put(rec->st.ps, v); rec->m.ps = true; return D3D_OK; }
    if (st.ps != v) { cmd1(X3D_C_PS, v ? v->handle : 0); put(st.ps, v); } return D3D_OK;
}
static inline void copy4(void *d, const void *s, unsigned n)     /* n times 16 bytes; n is small */
{
#ifdef __SSE__
    typedef float V __attribute__((vector_size(16), aligned(1))); V *a = (V *)d; const V *b = (const V *)s; while (n--) *a++ = *b++;
#else
    memcpy(d, s, n * 16);
#endif
}
STDMETHODIMP Device::SetVertexShaderConstantF(UINT i, const float *v, UINT n)
{
    G; if (i >= 256 || n > 256 - i || !v) BAD; if (!n) return D3D_OK;
    if (rec) { memcpy(rec->st.vsf[i], v, n * 16); for (UINT k = 0; k < n; k++) rec->m.vsf.set(i + k); return D3D_OK; }
    copy4(st.vsf[i], v, n); uint32_t *p = cmd(X3D_C_VSF, 1 + n * 4); p[0] = i; copy4(p + 1, v, n); return D3D_OK;
}
STDMETHODIMP Device::SetPixelShaderConstantF(UINT i, const float *v, UINT n)
{
    G; if (i >= 224 || n > 224 - i || !v) BAD; if (!n) return D3D_OK;
    if (rec) { memcpy(rec->st.psf[i], v, n * 16); for (UINT k = 0; k < n; k++) rec->m.psf.set(i + k); return D3D_OK; }
    copy4(st.psf[i], v, n); uint32_t *p = cmd(X3D_C_PSF, 1 + n * 4); p[0] = i; copy4(p + 1, v, n); return D3D_OK;
}
#define CONST_SET(NAME, T, FIELD, MASK, SIZE, OP) STDMETHODIMP Device::NAME(UINT i, const T *v, UINT n) \
{ \
    G; if (i >= 16 || !v) BAD; if (n > 16 - i) n = 16 - i; if (!n) return D3D_OK; State &t = rec ? rec->st : st; memcpy(&t.FIELD[i], v, n * SIZE); \
    if (rec) { for (UINT k = 0; k < n; k++) rec->m.MASK |= 1u << (i + k); return D3D_OK; } \
    uint32_t *p = cmd(OP, 1 + n * SIZE / 4); p[0] = i; memcpy(p + 1, v, n * SIZE); return D3D_OK; \
}
CONST_SET(SetVertexShaderConstantI, int, vsi, vsi, 16, X3D_C_VSI) CONST_SET(SetVertexShaderConstantB, BOOL, vsb, vsb, 4, X3D_C_VSB)
CONST_SET(SetPixelShaderConstantI, int, psi, psi, 16, X3D_C_PSI) CONST_SET(SetPixelShaderConstantB, BOOL, psb, psb, 4, X3D_C_PSB)
STDMETHODIMP Device::SetTransform(D3DTRANSFORMSTATETYPE t, const D3DMATRIX *m)
{
    G; int i = matrix_of(t); if (i < 0) return D3D_OK; if (rec) { rec->st.tr[i] = *m; rec->m.tr.set(i); return D3D_OK; }
    st.tr[i] = *m; uint32_t *p = cmd(X3D_C_TRANSFORM, 17); p[0] = i; copy4(p + 1, m, 4); return D3D_OK;
}
STDMETHODIMP Device::MultiplyTransform(D3DTRANSFORMSTATETYPE t, const D3DMATRIX *m)
{
    G; int i = matrix_of(t); if (i < 0) return D3D_OK; const D3DMATRIX &b = st.tr[i]; D3DMATRIX r;
    for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) r.m[y][x] = m->m[y][0] * b.m[0][x] + m->m[y][1] * b.m[1][x] + m->m[y][2] * b.m[2][x] + m->m[y][3] * b.m[3][x];
    StateBlock *o = rec; rec = NULL; HRESULT hr = SetTransform(t, &r); rec = o; return hr;      /* this one is never recorded */
}
STDMETHODIMP Device::SetViewport(const D3DVIEWPORT9 *v)
{
    G; if (rec) { rec->st.vp = *v; rec->m.vp = true; return D3D_OK; }
    if (memcmp(&st.vp, v, sizeof *v)) { st.vp = *v; memcpy(cmd(X3D_C_VIEWPORT, 6), v, 24); } return D3D_OK;
}
STDMETHODIMP Device::SetScissorRect(const RECT *r)
{
    G; if (rec) { rec->st.sc = *r; rec->m.sc = true; return D3D_OK; }
    if (memcmp(&st.sc, r, sizeof *r)) { st.sc = *r; memcpy(cmd(X3D_C_SCISSOR, 4), r, 16); } return D3D_OK;
}
STDMETHODIMP Device::SetMaterial(const D3DMATERIAL9 *m)
{
    G; if (rec) { rec->st.mat = *m; rec->m.mat = true; return D3D_OK; }
    if (memcmp(&st.mat, m, sizeof *m)) { st.mat = *m; memcpy(cmd(X3D_C_MATERIAL, sizeof *m / 4), m, sizeof *m); } return D3D_OK;
}
STDMETHODIMP Device::SetLight(DWORD i, const D3DLIGHT9 *l)
{
    G; if ((unsigned)l->Type - 1 > 2) BAD; State &t = rec ? rec->st : st; LightOf *o = light_of(t, i, true); o->l = *l; o->set = true;
    if (rec) rec->m.lights = true; else { uint32_t *p = cmd(X3D_C_LIGHT, 1 + sizeof *l / 4); p[0] = i; memcpy(p + 1, l, sizeof *l); } return D3D_OK;
}
STDMETHODIMP Device::LightEnable(DWORD i, BOOL on)
{
    G; State &t = rec ? rec->st : st; LightOf *o = light_of(t, i, false); if (!o) { o = light_of(t, i, true); o->set = true; if (!rec) { uint32_t *p = cmd(X3D_C_LIGHT, 1 + sizeof o->l / 4); p[0] = i; memcpy(p + 1, &o->l, sizeof o->l); } }
    if (rec) { o->on = on; rec->m.lights = true; } else if (o->on != !!on) { o->on = on; cmd2(X3D_C_LIGHT_ON, i, !!on); } return D3D_OK;
}
STDMETHODIMP Device::SetClipPlane(DWORD i, const float *f)
{
    G; if (i > 5) return D3D_OK; if (rec) { memcpy(rec->st.clip[i], f, 16); rec->m.clip |= 1u << i; return D3D_OK; }
    if (memcmp(st.clip[i], f, 16)) { memcpy(st.clip[i], f, 16); uint32_t *p = cmd(X3D_C_CLIP, 5); p[0] = i; memcpy(p + 1, f, 16); } return D3D_OK;
}
HRESULT Device::set_rt(unsigned i, Surface *s)
{
    G; if (s && !(s->pic->usage & D3DUSAGE_RENDERTARGET)) BAD;
    if (rt[i] != s) { cmd3(X3D_C_RT, i, s ? s->pic->handle : 0, s ? s->level | s->face << 4 : 0); put_surface(rt[i], s); }
    if (s) s->pic->stale[s->face] |= 1 << s->level;
    if (!i) { D3DVIEWPORT9 v = { 0, 0, s->pic->lv[s->level].w, s->pic->lv[s->level].h, 0, 1 }; RECT r = { 0, 0, (LONG)v.Width, (LONG)v.Height }; StateBlock *o = rec; rec = NULL; SetViewport(&v); SetScissorRect(&r); rec = o; }
    return D3D_OK;
}
void Device::in_use(Pic *p, unsigned face, unsigned level) { for (Surface *s : { rt[0], rt[1], rt[2], rt[3], ds }) if (s && s->pic == p && s->face == face && s->level == level) p->stale[face] |= 1 << level; }
HRESULT Device::set_ds(Surface *s)
{
    G; if (s && !(s->pic->usage & D3DUSAGE_DEPTHSTENCIL)) BAD; if (s && s->pic->lockable) s->pic->stale[s->face] |= 1 << s->level;
    if (ds != s) { cmd2(X3D_C_DS, s ? s->pic->handle : 0, s ? s->level | s->face << 4 : 0); put_surface(ds, s); } return D3D_OK;
}

/* ---------- the device: drawing ---------- */
STDMETHODIMP Device::Clear(DWORD n, const D3DRECT *r, DWORD f, D3DCOLOR c, float z, DWORD s)
{
    G; if (!n && r) return D3D_OK; if (n && !r) n = 0; if ((f & (D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL)) && !ds) BAD;
    for (;;) { unsigned k = n > 1000 ? 1000 : n; uint32_t *p = cmd(X3D_C_CLEAR, 4 + k * 4); p[0] = f; p[1] = c; memcpy(p + 2, &z, 4); p[3] = s; if (k) memcpy(p + 4, r, k * 16); n -= k; r += k; if (!n) break; }
    return D3D_OK;
}
static unsigned corners(D3DPRIMITIVETYPE t, unsigned n);
void Device::push_open(unsigned first, unsigned n, unsigned istart, unsigned icount)      /* buffers that are open, but used already: only what this drawing needs */
{
    for (auto &x : st.stream) if (x.vb && x.vb->locks) { if (x.freq & D3DSTREAMSOURCE_INSTANCEDATA) x.vb->push(0, x.vb->size); else x.vb->push(x.offset + first * x.stride, x.offset + (first + n) * x.stride); }
    if (icount && st.ib && st.ib->locks) { unsigned b = st.ib->fmt == D3DFMT_INDEX32 ? 4 : 2; st.ib->push(istart * b, (istart + icount) * b); }
}
STDMETHODIMP Device::DrawPrimitive(D3DPRIMITIVETYPE t, UINT s, UINT n) { G; if (!st.decl && !st.vs) BAD; if (n && drawing()) { if (open_bufs) push_open(s, corners(t, n), 0, 0); cmd3(X3D_C_DRAW, t, s, n); } return D3D_OK; }
STDMETHODIMP Device::DrawIndexedPrimitive(D3DPRIMITIVETYPE t, INT b, UINT m, UINT v, UINT s, UINT n)
{
    G; if (!st.decl && !st.vs) BAD; if (!n) return D3D_OK; if (!st.ib) BAD; drawing(); if (open_bufs) push_open(b + m, v, s, corners(t, n)); uint32_t *p = cmd(X3D_C_DRAW_INDEXED, 6); p[0] = t; p[1] = b; p[2] = m; p[3] = v; p[4] = s; p[5] = n; return D3D_OK;
}
static unsigned corners(D3DPRIMITIVETYPE t, unsigned n)
{
    switch (t) { case D3DPT_POINTLIST: return n; case D3DPT_LINELIST: return n * 2; case D3DPT_LINESTRIP: return n + 1; case D3DPT_TRIANGLELIST: return n * 3; case D3DPT_TRIANGLESTRIP: case D3DPT_TRIANGLEFAN: return n + 2; default: return 0; }
}
STDMETHODIMP Device::DrawPrimitiveUP(D3DPRIMITIVETYPE t, UINT n, const void *v, UINT s)
{
    G; if (!st.decl && !st.vs) BAD; unsigned bytes = corners(t, n) * s; if (!bytes || !v) return D3D_OK; drawing(); bool big = bytes > 4096;
    uint32_t *p = big ? far_cmd(X3D_C_DRAW_UP, 7) : cmd(X3D_C_DRAW_UP, 7 + (bytes + 3) / 4); p[0] = t; p[1] = n; p[2] = s; p[3] = bytes; p[4] = p[5] = p[6] = 0;
    if (big) send(v, bytes, 1, 1, bytes, bytes); else memcpy(p + 7, v, bytes);
    after_up(s); return D3D_OK;
}
STDMETHODIMP Device::DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE t, UINT m, UINT nv, UINT n, const void *i, D3DFORMAT f, const void *v, UINT s)
{
    G; unsigned is = f == D3DFMT_INDEX32 ? 4 : 2, vb = nv * s, ib = corners(t, n) * is, va = (vb + 3) & ~3, all = va + ((ib + 3) & ~3); if (!st.decl && !st.vs) BAD; if (!ib || !vb || !i || !v) return D3D_OK; drawing();
    bool big = all > 4096; uint32_t *p = big ? far_cmd(X3D_C_DRAW_UP, 7) : cmd(X3D_C_DRAW_UP, 7 + all / 4); p[0] = t; p[1] = n; p[2] = s; p[3] = va; p[4] = ib; p[5] = is; p[6] = m;
    char *o = big ? (char *)malloc(all) : (char *)(p + 7); memcpy(o, (const char *)v + m * s, vb); memcpy(o + va, i, ib); if (big) { send(o, all, 1, 1, all, all); free(o); }
    after_up(0); StateBlock *r = rec; rec = NULL; SetIndices(NULL); rec = r; return D3D_OK;
}

/* ---------- the device: making things ---------- */
Pic *Device::new_pic(Pic *p, unsigned kind, unsigned w, unsigned h, unsigned d, unsigned levels, DWORD usage, D3DFORMAT f, D3DPOOL pool, D3DMULTISAMPLE_TYPE ms, DWORD msq, bool lockable)
{
    p->init(this, kind, w, h, d, levels, usage, f, pool); p->ms = ms; p->msq = msq; p->lockable = lockable;
    if (p->on_app()) { vram += p->face_size * p->faces; p->handle = handle(); uint32_t *q = cmd(X3D_C_NEW_TEXTURE, 9); q[0] = p->handle; q[1] = kind; q[2] = w; q[3] = h; q[4] = d; q[5] = p->levels; q[6] = usage; q[7] = f; q[8] = ms; }
    return p;
}
static bool sizes_ok(unsigned w, unsigned h, unsigned d, D3DFORMAT f) { unsigned a, b, c; return w && h && d && w <= 16384 && h <= 16384 && d <= 2048 && fmt_size(f, &a, &b, &c); }
static bool can_lock(DWORD u, D3DPOOL p, D3DFORMAT f) { return p != D3DPOOL_DEFAULT || (u & D3DUSAGE_DYNAMIC) || f == D3DFMT_D16_LOCKABLE || f == D3DFMT_D32F_LOCKABLE; }
static bool pool_ok(DWORD u, D3DPOOL p, D3DFORMAT f)
{
    if ((u & (D3DUSAGE_RENDERTARGET | D3DUSAGE_DEPTHSTENCIL)) && p != D3DPOOL_DEFAULT) return false;
    if (p == D3DPOOL_MANAGED && (u & D3DUSAGE_DYNAMIC)) return false;
    return p == D3DPOOL_SYSTEMMEM || p == D3DPOOL_SCRATCH || is_depth(f) || (fmt_use(f) & 1);
}
STDMETHODIMP Device::CreateTexture(UINT w, UINT h, UINT l, DWORD u, D3DFORMAT f, D3DPOOL p, IDirect3DTexture9 **t, HANDLE *x)
{
    G; if (!t) BAD; *t = NULL; if (x && !ex) return E_NOTIMPL; if (x && p != D3DPOOL_DEFAULT && (p != D3DPOOL_SYSTEMMEM || l != 1)) BAD; if (!sizes_ok(w, h, 1, f) || !pool_ok(u, p, f)) { say("no texture %ux%u format %u pool %u usage %lx", w, h, f, p, u); static int said; if (said++ < 6) note("wants a picture that is not possible: %ux%u, format %x, pool %u, usage %lx", w, h, (unsigned)f, p, u); BAD; }
    Tex2D *o = new Tex2D(this); new_pic(&o->pic, 0, w, h, 1, l, u, f, p, D3DMULTISAMPLE_NONE, 0, can_lock(u, p, f)); if (x && p == D3DPOOL_SYSTEMMEM) o->pic.use_memory(*x); o->AddRef(); *t = o; return D3D_OK;
}
STDMETHODIMP Device::CreateCubeTexture(UINT e, UINT l, DWORD u, D3DFORMAT f, D3DPOOL p, IDirect3DCubeTexture9 **t, HANDLE *)
{
    G; if (!t) BAD; *t = NULL; if (!sizes_ok(e, e, 1, f) || !pool_ok(u, p, f)) BAD;
    TexCube *o = new TexCube(this); new_pic(&o->pic, 1, e, e, 1, l, u, f, p, D3DMULTISAMPLE_NONE, 0, can_lock(u, p, f)); o->AddRef(); *t = o; return D3D_OK;
}
STDMETHODIMP Device::CreateVolumeTexture(UINT w, UINT h, UINT d, UINT l, DWORD u, D3DFORMAT f, D3DPOOL p, IDirect3DVolumeTexture9 **t, HANDLE *)
{
    G; if (!t) BAD; *t = NULL; if (!sizes_ok(w, h, d, f) || !pool_ok(u, p, f) || (u & (D3DUSAGE_RENDERTARGET | D3DUSAGE_DEPTHSTENCIL))) BAD;
    TexVolume *o = new TexVolume(this); new_pic(&o->pic, 2, w, h, d, l, u, f, p, D3DMULTISAMPLE_NONE, 0, can_lock(u, p, f)); o->AddRef(); *t = o; return D3D_OK;
}
Surface *Device::new_surface(unsigned w, unsigned h, DWORD usage, D3DFORMAT f, D3DPOOL pool, D3DMULTISAMPLE_TYPE ms, DWORD msq, bool lockable)
{
    Surface *s = new Surface(this, NULL, 0, 0, NULL, NULL); s->pic = new_pic(&s->single, 3, w, h, 1, 1, usage, f, pool, ms, msq, lockable); return s;
}
STDMETHODIMP Device::CreateRenderTarget(UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE m, DWORD q, BOOL l, IDirect3DSurface9 **s, HANDLE *)
{
    G; if (!s) BAD; *s = NULL; if (!sizes_ok(w, h, 1, f) || !(fmt_use(f) & 2) || (q > 0 && m != D3DMULTISAMPLE_NONE) || !((unsigned)m < 3 || m == D3DMULTISAMPLE_4_SAMPLES)) BAD; *s = new_surface(w, h, D3DUSAGE_RENDERTARGET, f, D3DPOOL_DEFAULT, m, q, l); (*s)->AddRef(); return D3D_OK;
}
STDMETHODIMP Device::CreateDepthStencilSurface(UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE m, DWORD q, BOOL, IDirect3DSurface9 **s, HANDLE *)
{
    G; if (!s) BAD; *s = NULL; if (!sizes_ok(w, h, 1, f) || !is_depth(f) || (q > 0 && m != D3DMULTISAMPLE_NONE) || !((unsigned)m < 3 || m == D3DMULTISAMPLE_4_SAMPLES)) BAD; *s = new_surface(w, h, D3DUSAGE_DEPTHSTENCIL, f, D3DPOOL_DEFAULT, m, q, f == D3DFMT_D16_LOCKABLE || f == D3DFMT_D32F_LOCKABLE); (*s)->AddRef(); return D3D_OK;
}
STDMETHODIMP Device::CreateOffscreenPlainSurface(UINT w, UINT h, D3DFORMAT f, D3DPOOL p, IDirect3DSurface9 **s, HANDLE *x)
{
    G; if (!s) BAD; *s = NULL; if (x && !ex) return E_NOTIMPL; if (!sizes_ok(w, h, 1, f) || p == D3DPOOL_MANAGED) BAD; if (p == D3DPOOL_DEFAULT && !(fmt_use(f) & 1)) BAD; Surface *o = new_surface(w, h, 0, f, p, D3DMULTISAMPLE_NONE, 0, true); if (x && p == D3DPOOL_SYSTEMMEM) o->pic->use_memory(*x); o->AddRef(); *s = o; return D3D_OK;
}
STDMETHODIMP Device::CreateVertexBuffer(UINT n, DWORD u, DWORD fvf, D3DPOOL p, IDirect3DVertexBuffer9 **b, HANDLE *)
{
    G; if (!b) BAD; *b = NULL; if (!n) BAD; VBuf *o = new VBuf(this); o->size = n; o->usage = u; o->fvf = fvf; o->pool = p; o->handle = handle();
    uint32_t *q = cmd(X3D_C_NEW_BUFFER, 5); q[0] = o->handle; q[1] = 0; q[2] = n; q[3] = u; q[4] = 0; o->AddRef(); *b = o; return D3D_OK;
}
STDMETHODIMP Device::CreateIndexBuffer(UINT n, DWORD u, D3DFORMAT f, D3DPOOL p, IDirect3DIndexBuffer9 **b, HANDLE *)
{
    G; if (!b) BAD; *b = NULL; if (!n) BAD; IBuf *o = new IBuf(this); o->size = n; o->usage = u; o->fmt = f; o->pool = p; o->handle = handle();
    uint32_t *q = cmd(X3D_C_NEW_BUFFER, 5); q[0] = o->handle; q[1] = 1; q[2] = n; q[3] = u; q[4] = f == D3DFMT_INDEX32 ? 4 : 2; o->AddRef(); *b = o; return D3D_OK;
}
Decl *Device::new_decl(const D3DVERTEXELEMENT9 *e)
{
    unsigned n = 0; for (; e[n].Stream != 0xff; ) { if (e[n].Type == D3DDECLTYPE_UNUSED || e[n].Offset % 4) return NULL; if (++n > MAXD3DDECLLENGTH) return NULL; }
    Decl *d = new Decl(this); d->n = n + 1; memcpy(d->e, e, (n + 1) * sizeof *e); d->handle = handle(); uint32_t *q = cmd(X3D_C_NEW_DECL, 1 + n * 2); q[0] = d->handle; memcpy(q + 1, e, n * 8); return d;
}
STDMETHODIMP Device::CreateVertexDeclaration(const D3DVERTEXELEMENT9 *e, IDirect3DVertexDeclaration9 **d) { G; if (!e || !d) BAD; Decl *o = new_decl(e); if (!o) return E_FAIL; o->AddRef(); *d = o; return D3D_OK; }
STDMETHODIMP Device::SetFVF(DWORD f)
{
    G; if (!f) return D3D_OK; Decl *d = NULL; for (unsigned i = 0; i < nfvfs; i++) if (fvfs[i]->fvf == f) d = fvfs[i];
    if (!d) {
        D3DVERTEXELEMENT9 e[20]; unsigned n = 0, o = 0; const BYTE fl[] = { D3DDECLTYPE_FLOAT1, D3DDECLTYPE_FLOAT2, D3DDECLTYPE_FLOAT3, D3DDECLTYPE_FLOAT4 }, sz[] = { 4, 8, 12, 16 };
        auto add = [&](BYTE type, unsigned size, BYTE usage, BYTE index) { D3DVERTEXELEMENT9 x = { 0, (WORD)o, type, D3DDECLMETHOD_DEFAULT, usage, index }; e[n++] = x; o += size; };
        unsigned pos = f & D3DFVF_POSITION_MASK, blend = 0;
        if (pos == D3DFVF_XYZRHW) add(D3DDECLTYPE_FLOAT4, 16, D3DDECLUSAGE_POSITIONT, 0); else if (pos == D3DFVF_XYZW) add(D3DDECLTYPE_FLOAT4, 16, D3DDECLUSAGE_POSITION, 0); else if (pos) { add(D3DDECLTYPE_FLOAT3, 12, D3DDECLUSAGE_POSITION, 0); if (pos >= D3DFVF_XYZB1) blend = (pos - D3DFVF_XYZB1) / 2 + 1; }
        if (blend) {
            bool last = (f & (D3DFVF_LASTBETA_UBYTE4 | D3DFVF_LASTBETA_D3DCOLOR)) || blend == 5; unsigned w = blend - last; if (w > 4) w = 4;
            if (w) add(fl[w - 1], sz[w - 1], D3DDECLUSAGE_BLENDWEIGHT, 0); if (last) add(f & D3DFVF_LASTBETA_D3DCOLOR ? D3DDECLTYPE_D3DCOLOR : f & D3DFVF_LASTBETA_UBYTE4 ? D3DDECLTYPE_UBYTE4 : D3DDECLTYPE_FLOAT1, 4, D3DDECLUSAGE_BLENDINDICES, 0);
        }
        if (f & D3DFVF_NORMAL) add(D3DDECLTYPE_FLOAT3, 12, D3DDECLUSAGE_NORMAL, 0); if (f & D3DFVF_PSIZE) add(D3DDECLTYPE_FLOAT1, 4, D3DDECLUSAGE_PSIZE, 0);
        if (f & D3DFVF_DIFFUSE) add(D3DDECLTYPE_D3DCOLOR, 4, D3DDECLUSAGE_COLOR, 0); if (f & D3DFVF_SPECULAR) add(D3DDECLTYPE_D3DCOLOR, 4, D3DDECLUSAGE_COLOR, 1);
        for (unsigned i = 0; i < ((f & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT) && i < 8; i++) { static const BYTE c[] = { 2, 3, 4, 1 }; unsigned k = c[f >> (16 + i * 2) & 3]; add(fl[k - 1], sz[k - 1], D3DDECLUSAGE_TEXCOORD, i); }
        D3DVERTEXELEMENT9 end = D3DDECL_END(); e[n] = end; d = new_decl(e); d->fvf = f; d->hold(); fvfs = (Decl **)realloc(fvfs, (nfvfs + 1) * sizeof *fvfs); fvfs[nfvfs++] = d;
    }
    State &t = rec ? rec->st : st; if (rec) rec->m.decl = true; else if (st.decl != d) cmd1(X3D_C_DECL, d->handle);
    put(t.decl, d); t.fvf = f; return D3D_OK;
}
static unsigned program_words(const DWORD *c)
{
    unsigned n = 1, major = c[0] >> 8 & 255;
    while (c[n] != 0xffff && n < 100000) {
        if ((c[n] & 0xffff) == 0xfffe) { n += 1 + (c[n] >> 16 & 0x7fff); continue; }                 /* a comment */
        if (major >= 2) n += 1 + (c[n] >> 24 & 15);
        else if ((c[n] & 0xffff) == D3DSIO_DEF) n += 6; else { n++; while (c[n] & 0x80000000) n++; }
    }
    return n + 1;
}
/* As Windows, refuse programs for the processor (vs_3_sw ...) and constants that the version does not have: games with several ways to draw try them and take the first that works */
static bool program_ok(const DWORD *c, unsigned kind, bool software)
{
    unsigned major = c[0] >> 8 & 255, minor = c[0] & 255, floats, others; if (!major || major > 3 || (minor == 255 && (kind || !software || major < 2))) return false;
    if (!kind) floats = software ? 8192 : 256, others = software ? 2048 : 16; else floats = major == 1 ? 8 : major == 2 ? 32 : 224, others = major == 3 || (major == 2 && minor) ? 16 : 0;
    for (unsigned n = 1; c[n] != 0xffff && n < 100000;) {
        DWORD op = c[n] & 0xffff; unsigned len = 0; if (op == 0xfffe) { n += 1 + (c[n] >> 16 & 0x7fff); continue; }
        if (major >= 2) len = c[n] >> 24 & 15; else if (op == D3DSIO_DEF) len = 5; else while (c[n + 1 + len] & 0x80000000) len++;
        unsigned k = op == D3DSIO_DCL ? 2 : 1, to = op == D3DSIO_DEF || op == D3DSIO_DEFI || op == D3DSIO_DEFB ? 1 : len;
        for (; k <= to; k++) {
            DWORD t = c[n + k]; unsigned type = (t >> 28 & 7) | (t >> 8 & 0x18), num = t & 0x7ff; if (!(t & 0x80000000)) continue;
            if (type == D3DSPR_CONST2 || type == D3DSPR_CONST3 || type == D3DSPR_CONST4) num += 2048 * (type - D3DSPR_CONST2 + 1), type = D3DSPR_CONST;
            if ((type == D3DSPR_CONST && num >= floats) || ((type == D3DSPR_CONSTINT || type == D3DSPR_CONSTBOOL) && num >= others)) return false;
        }
        n += 1 + len;
    }
    return true;
}
template<class P, class I> static HRESULT new_program(Device *d, const DWORD *c, I **s, unsigned kind)
{
    if (!program_ok(c, kind, d->cp.BehaviorFlags & (D3DCREATE_SOFTWARE_VERTEXPROCESSING | D3DCREATE_MIXED_VERTEXPROCESSING))) { *s = NULL; return D3DERR_INVALIDCALL; }
    P *o = new P(d); o->words = program_words(c); o->code = (DWORD *)malloc(o->words * 4); memcpy(o->code, c, o->words * 4); o->handle = d->handle();
    if (o->words < 4096) { uint32_t *p = d->cmd(X3D_C_NEW_SHADER, 3 + o->words); p[0] = o->handle; p[1] = kind; p[2] = o->words; memcpy(p + 3, c, o->words * 4); }
    else { uint32_t *p = d->far_cmd(X3D_C_NEW_SHADER, 3); p[0] = o->handle; p[1] = kind; p[2] = o->words; d->send(c, o->words * 4, 1, 1, o->words * 4, o->words * 4); }
    o->AddRef(); *s = o; return D3D_OK;
}
STDMETHODIMP Device::CreateVertexShader(const DWORD *c, IDirect3DVertexShader9 **s) { G; if (!c || !s || c[0] >> 16 != 0xfffe) BAD; return new_program<VShader>(this, c, s, 0); }
STDMETHODIMP Device::CreatePixelShader(const DWORD *c, IDirect3DPixelShader9 **s) { G; if (!c || !s || c[0] >> 16 != 0xffff) BAD; return new_program<PShader>(this, c, s, 1); }
STDMETHODIMP Device::CreateQuery(D3DQUERYTYPE t, IDirect3DQuery9 **q)
{
    G; if (t != D3DQUERYTYPE_EVENT && t != D3DQUERYTYPE_OCCLUSION && t != D3DQUERYTYPE_TIMESTAMP && t != D3DQUERYTYPE_TIMESTAMPFREQ && t != D3DQUERYTYPE_TIMESTAMPDISJOINT) return D3DERR_NOTAVAILABLE;
    if (!q) return D3D_OK; Query *o = new Query(this, t); o->handle = handle(); cmd2(X3D_C_NEW_QUERY, o->handle, t); o->AddRef(); *q = o; return D3D_OK;
}

/* ---------- the device: copying ---------- */
STDMETHODIMP Device::EvictManagedResources() { G; evictions++; for (unsigned i = 0; i < SAMPLERS; i++) if (st.tex[i] && tex_of(st.tex[i])->pic.pool == D3DPOOL_MANAGED) tex_new |= 1u << i; return D3D_OK; }
STDMETHODIMP Device::UpdateSurface(IDirect3DSurface9 *si, const RECT *r, IDirect3DSurface9 *di, const POINT *at)
{
    G; Surface *s = static_cast<Surface *>(si), *d = static_cast<Surface *>(di); if (!s || !d || s->pic->pool != D3DPOOL_SYSTEMMEM || d->pic->pool != D3DPOOL_DEFAULT || s->pic->fmt != d->pic->fmt) BAD;
    const Level &l = s->pic->lv[s->level], &m = d->pic->lv[d->level]; RECT a = { 0, 0, (LONG)l.w, (LONG)l.h }; if (r) a = *r; LONG x = at ? at->x : 0, y = at ? at->y : 0; Pic *p = d->pic;
    if (x + a.right - a.left > (LONG)m.w) a.right = a.left + m.w - x; if (y + a.bottom - a.top > (LONG)m.h) a.bottom = a.top + m.h - y; if (a.right <= a.left || a.bottom <= a.top) return D3D_OK;
    s->pic->need(); unsigned row = ((a.right - a.left + p->bw - 1) / p->bw) * p->bytes, rows = (a.bottom - a.top + p->bh - 1) / p->bh;
    uint32_t *q = far_cmd(X3D_C_PUT_TEXTURE, 9); q[0] = p->handle; q[1] = d->level | d->face << 4; q[2] = x; q[3] = y; q[4] = 0; q[5] = a.right - a.left; q[6] = a.bottom - a.top; q[7] = 1; q[8] = row;
    send(s->pic->at(s->face, s->level, a.left, a.top, 0), row, rows, 1, l.pitch, l.slice); if (p->lockable) p->stale[d->face] |= 1 << d->level; if (p->autogen) cmd1(X3D_C_MIPS, p->handle); return D3D_OK;
}
STDMETHODIMP Device::UpdateTexture(IDirect3DBaseTexture9 *si, IDirect3DBaseTexture9 *di)
{
    G; if (!si || !di) BAD; Pic &s = tex_of(si)->pic, &d = tex_of(di)->pic; if (s.pool != D3DPOOL_SYSTEMMEM || d.pool != D3DPOOL_DEFAULT || s.kind != d.kind || s.fmt != d.fmt) BAD;
    unsigned skip = 0; while (skip < s.levels && (s.lv[skip].w > d.lv[0].w || s.lv[skip].h > d.lv[0].h)) skip++; s.need();
    for (unsigned f = 0; f < s.faces; f++) for (unsigned i = 0; i < d.levels && i + skip < s.levels; i++) {
        D3DBOX &b = s.dirty(f, i + skip); if (!b.Right) continue; const Level &l = s.lv[i + skip]; if (d.autogen && i) { b.Right = 0; continue; }
        unsigned row = ((b.Right + s.bw - 1) / s.bw - b.Left / s.bw) * s.bytes, rows = (b.Bottom + s.bh - 1) / s.bh - b.Top / s.bh, *q = far_cmd(X3D_C_PUT_TEXTURE, 9);
        q[0] = d.handle; q[1] = i | f << 4; q[2] = b.Left; q[3] = b.Top; q[4] = b.Front; q[5] = b.Right - b.Left; q[6] = b.Bottom - b.Top; q[7] = b.Back - b.Front; q[8] = row;
        send(s.at(f, i + skip, b.Left, b.Top, b.Front), row, rows, b.Back - b.Front, l.pitch, l.slice); b.Right = 0; if (d.lockable) d.stale[f] |= 1 << i;
    }
    if (d.autogen) cmd1(X3D_C_MIPS, d.handle); return D3D_OK;
}
STDMETHODIMP Device::GetRenderTargetData(IDirect3DSurface9 *si, IDirect3DSurface9 *di)
{
    G; Surface *s = static_cast<Surface *>(si), *d = static_cast<Surface *>(di); if (!s || !d || d->pic->pool != D3DPOOL_SYSTEMMEM || s->pic->fmt != d->pic->fmt || s->pic->ms || !(s->pic->usage & D3DUSAGE_RENDERTARGET)) BAD;
    const Level &l = s->pic->lv[s->level], &m = d->pic->lv[d->level]; if (l.w != m.w || l.h != m.h) BAD; D3DBOX b = { 0, 0, l.w, l.h, 0, 1 };
    d->pic->need(); read(s->pic->handle, s->level | s->face << 4, b, d->pic->at(d->face, d->level, 0, 0, 0), l.w * s->pic->bytes, l.h, m.pitch, m.slice); d->pic->touch(d->face, d->level, NULL); return D3D_OK;
}
STDMETHODIMP Device::StretchRect(IDirect3DSurface9 *si, const RECT *sr, IDirect3DSurface9 *di, const RECT *dr, D3DTEXTUREFILTERTYPE f)
{
    G; Surface *s = static_cast<Surface *>(si), *d = static_cast<Surface *>(di); if (!s || !d || s->pic->pool != D3DPOOL_DEFAULT || d->pic->pool != D3DPOOL_DEFAULT || (f != D3DTEXF_NONE && f != D3DTEXF_POINT && f != D3DTEXF_LINEAR)) BAD;
    const Level &l = s->pic->lv[s->level], &m = d->pic->lv[d->level]; RECT a = { 0, 0, (LONG)l.w, (LONG)l.h }, b = { 0, 0, (LONG)m.w, (LONG)m.h }; if (sr) a = *sr; if (dr) b = *dr;
    if (a.left >= a.right || a.top >= a.bottom || b.left >= b.right || b.top >= b.bottom || a.left < 0 || a.top < 0 || b.left < 0 || b.top < 0 || a.right > (LONG)l.w || a.bottom > (LONG)l.h || b.right > (LONG)m.w || b.bottom > (LONG)m.h) BAD;
    if (is_depth(s->pic->fmt) || is_depth(d->pic->fmt)) { if (scene || !is_depth(s->pic->fmt) || !is_depth(d->pic->fmt) || l.w != m.w || l.h != m.h || a.left || a.top || b.left || b.top || a.right != (LONG)l.w || a.bottom != (LONG)l.h || b.right != (LONG)m.w || b.bottom != (LONG)m.h) BAD; }
    else if (d->pic->kind != 3) { if (!(d->pic->usage & D3DUSAGE_RENDERTARGET)) BAD; }                 /* into a texture only if it is a target */
    else if (!(d->pic->usage & D3DUSAGE_RENDERTARGET) && (s->pic->kind != 3 || (s->pic->usage & D3DUSAGE_RENDERTARGET) || a.right - a.left != b.right - b.left || a.bottom - a.top != b.bottom - b.top)) BAD;      /* plain surfaces only among themselves, in the same size */
    uint32_t *p = cmd(X3D_C_STRETCH, 13); p[0] = s->pic->handle; p[1] = s->level | s->face << 4; memcpy(p + 2, &a, 16); p[6] = d->pic->handle; p[7] = d->level | d->face << 4; memcpy(p + 8, &b, 16); p[12] = f;
    d->pic->stale[d->face] |= 1 << d->level; return D3D_OK;
}
STDMETHODIMP Device::ColorFill(IDirect3DSurface9 *si, const RECT *r, D3DCOLOR c)
{
    G; Surface *s = static_cast<Surface *>(si); if (!s || s->pic->pool != D3DPOOL_DEFAULT || is_depth(s->pic->fmt) || (s->box_of && !(s->pic->usage & D3DUSAGE_RENDERTARGET) && s->pic->kind != 3)) BAD; const Level &l = s->pic->lv[s->level]; RECT a = { 0, 0, (LONG)l.w, (LONG)l.h }; if (r) a = *r;
    if (s->pic->bw > 1 && ((a.left | a.right) % s->pic->bw || (a.top | a.bottom) % s->pic->bh) && r) BAD;
    uint32_t *p = cmd(X3D_C_FILL, 7); p[0] = s->pic->handle; p[1] = s->level | s->face << 4; memcpy(p + 2, &a, 16); p[6] = c; s->pic->stale[s->face] |= 1 << s->level; return D3D_OK;
}

/* ---------- state blocks ---------- */
StateBlock::~StateBlock() { state_free(st); }
static const BYTE pixel_rs[] = { 7, 8, 9, 14, 15, 16, 19, 20, 23, 24, 25, 26, 27, 36, 37, 38, 47, 52, 53, 54, 55, 56, 57, 58, 59, 60, 128, 129, 130, 131, 132, 133, 134, 135, 168, 171, 174, 175, 176, 185, 186, 187, 188, 189, 190, 191, 192, 193, 194, 195, 198, 199, 200, 201, 202, 203, 204, 205, 206, 207, 208, 209 };
static const BYTE vertex_rs[] = { D3DRS_SPECULARENABLE, 9, 22, 28, 34, 35, 36, 37, 38, 48, 136, 137, 139, 140, 141, 142, 143, 145, 146, 147, 148, 151, 152, 154, 155, 156, 157, 158, 159, 160, 161, 162, 163, 166, 167, 170, 172, 173, 178, 179, 180, 181, 182, 183, 184 };
static const BYTE pixel_ss[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 }, vertex_ss[] = { 13 };
static const BYTE pixel_tss[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 22, 23, 24, 26, 27, 28, 32 }, vertex_tss[] = { 11, 24 };
static void mask_for(Mask &m, D3DSTATEBLOCKTYPE t)
{
    memset(&m, 0, sizeof m); bool v = t != D3DSBT_PIXELSTATE, p = t != D3DSBT_VERTEXSTATE;
    if (t == D3DSBT_ALL) {
        for (unsigned i = 7; i < 210; i++) m.rs.set(i); for (unsigned i = 0; i < SAMPLERS; i++) m.ss[i] = 0x3ffe; for (unsigned i = 0; i < 8; i++) m.tss[i] = 0x1ffffffffull & ~1ull;
        m.tex = (1u << SAMPLERS) - 1; m.stream = m.freq = 0xffff; m.ib = m.mat = m.vp = m.sc = true; m.clip = 63; for (unsigned i = 0; i < MATRICES; i++) m.tr.set(i);
    }
    if (v) { for (BYTE i : vertex_rs) m.rs.set(i); for (unsigned i = 0; i < SAMPLERS; i++) for (BYTE k : vertex_ss) m.ss[i] |= 1u << k; for (unsigned i = 0; i < 8; i++) for (BYTE k : vertex_tss) m.tss[i] |= 1ull << k; for (unsigned i = 0; i < 256; i++) m.vsf.set(i); m.vsi = m.vsb = 0xffff; m.vs = m.decl = m.lights = true; m.freq = 0xffff; }
    if (p) { for (BYTE i : pixel_rs) m.rs.set(i); for (unsigned i = 0; i < SAMPLERS; i++) for (BYTE k : pixel_ss) m.ss[i] |= 1u << k; for (unsigned i = 0; i < 8; i++) for (BYTE k : pixel_tss) m.tss[i] |= 1ull << k; for (unsigned i = 0; i < 224; i++) m.psf.set(i); m.psi = m.psb = 0xffff; m.ps = true; }
}
STDMETHODIMP StateBlock::Capture()
{
    Lock g(dev); const State &d = dev->st; if (dev->rec) return D3DERR_INVALIDCALL;
    for (unsigned i = 0; i < 256; i++) if (m.rs.has(i)) st.rs[i] = d.rs[i];
    for (unsigned i = 0; i < SAMPLERS; i++) { for (unsigned k = 0; k < 14; k++) if (m.ss[i] >> k & 1) st.ss[i][k] = d.ss[i][k]; if (m.tex >> i & 1) slot_texture(st.tex[i], d.tex[i]); }
    for (unsigned i = 0; i < 8; i++) for (unsigned k = 0; k < 33; k++) if (m.tss[i] >> k & 1) st.tss[i][k] = d.tss[i][k];
    for (unsigned i = 0; i < 16; i++) { if (m.stream >> i & 1) { put(st.stream[i].vb, d.stream[i].vb); st.stream[i].offset = d.stream[i].offset; st.stream[i].stride = d.stream[i].stride; } if (m.freq >> i & 1) st.stream[i].freq = d.stream[i].freq; }
    if (m.ib) put(st.ib, d.ib); if (m.decl) { put(st.decl, d.decl); st.fvf = d.fvf; } if (m.vs) put(st.vs, d.vs); if (m.ps) put(st.ps, d.ps);
    for (unsigned i = 0; i < 256; i++) if (m.vsf.has(i)) memcpy(st.vsf[i], d.vsf[i], 16); for (unsigned i = 0; i < 224; i++) if (m.psf.has(i)) memcpy(st.psf[i], d.psf[i], 16);
    for (unsigned i = 0; i < 16; i++) { if (m.vsi >> i & 1) memcpy(st.vsi[i], d.vsi[i], 16); if (m.psi >> i & 1) memcpy(st.psi[i], d.psi[i], 16); if (m.vsb >> i & 1) st.vsb[i] = d.vsb[i]; if (m.psb >> i & 1) st.psb[i] = d.psb[i]; }
    for (unsigned i = 0; i < MATRICES; i++) if (m.tr.has(i)) st.tr[i] = d.tr[i];
    if (m.lights && recorded) for (unsigned i = 0; i < st.lights; i++) {       /* only the lights that were recorded; one that the device does not have (yet) is the usual one and off */
        LightOf *l = &st.light[i], *now = light_of(dev->st, l->index, false); if (now) { *l = *now; continue; }
        DWORD index = l->index; State none; memset(&none, 0, sizeof none); LightOf *f = light_of(none, index, true); f->set = true; *l = *f; free(none.light);
    } else if (m.lights) { free(st.light); st.lights = d.lights; st.light = NULL; if (d.lights) { st.light = (LightOf *)malloc(d.lights * sizeof *d.light); memcpy(st.light, d.light, d.lights * sizeof *d.light); } }
    if (m.mat) st.mat = d.mat; if (m.vp) st.vp = d.vp; if (m.sc) st.sc = d.sc; for (unsigned i = 0; i < 6; i++) if (m.clip >> i & 1) memcpy(st.clip[i], d.clip[i], 16);
    return D3D_OK;
}
STDMETHODIMP StateBlock::Apply()
{
    Lock g(dev); Device *d = dev; if (d->rec) return D3DERR_INVALIDCALL;
    for (unsigned w = 0; w < 8; w++) for (uint32_t b = m.rs.w[w]; b; b &= b - 1) { unsigned i = w * 32 + __builtin_ctz(b); if (d->st.rs[i] != st.rs[i]) d->SetRenderState((D3DRENDERSTATETYPE)i, st.rs[i]); }
    for (unsigned i = 0; i < SAMPLERS; i++) {
        unsigned n = i < 16 ? i : D3DVERTEXTEXTURESAMPLER0 + i - 16; if (m.tex >> i & 1) d->SetTexture(n, st.tex[i]);
        for (uint32_t b = m.ss[i]; b; b &= b - 1) { unsigned k = __builtin_ctz(b); if (d->st.ss[i][k] != st.ss[i][k]) d->SetSamplerState(n, (D3DSAMPLERSTATETYPE)k, st.ss[i][k]); }
    }
    for (unsigned i = 0; i < 8; i++) for (unsigned k = 1; k < 33; k++) if ((m.tss[i] >> k & 1) && d->st.tss[i][k] != st.tss[i][k]) d->SetTextureStageState(i, (D3DTEXTURESTAGESTATETYPE)k, st.tss[i][k]);
    for (unsigned i = 0; i < 16; i++) { if (m.stream >> i & 1) d->SetStreamSource(i, st.stream[i].vb, st.stream[i].offset, st.stream[i].stride); if (m.freq >> i & 1) d->SetStreamSourceFreq(i, st.stream[i].freq); }
    if (m.ib) d->SetIndices(st.ib); if (m.decl && st.decl) { d->SetVertexDeclaration(st.decl); d->st.fvf = st.fvf; } if (m.vs) d->SetVertexShader(st.vs); if (m.ps) d->SetPixelShader(st.ps);
#define RUNS(MASK, N, FIELD, CALL) for (unsigned i = 0; i < N;) { if (!m.MASK.has(i)) { i++; continue; } unsigned k = i; while (k < N && k - i < 64 && m.MASK.has(k)) k++; if (memcmp(d->st.FIELD[i], st.FIELD[i], (k - i) * 16)) d->CALL(i, st.FIELD[i], k - i); i = k; }
    RUNS(vsf, 256, vsf, SetVertexShaderConstantF) RUNS(psf, 224, psf, SetPixelShaderConstantF)
    for (unsigned i = 0; i < 16; i++) { if (m.vsi >> i & 1) d->SetVertexShaderConstantI(i, st.vsi[i], 1); if (m.psi >> i & 1) d->SetPixelShaderConstantI(i, st.psi[i], 1); if (m.vsb >> i & 1) d->SetVertexShaderConstantB(i, &st.vsb[i], 1); if (m.psb >> i & 1) d->SetPixelShaderConstantB(i, &st.psb[i], 1); }
    for (unsigned w = 0; w < 9; w++) for (uint32_t b = m.tr.w[w]; b; b &= b - 1) { unsigned i = w * 32 + __builtin_ctz(b); if (memcmp(&d->st.tr[i], &st.tr[i], 64)) d->SetTransform((D3DTRANSFORMSTATETYPE)(!i ? 2 : i == 1 ? 3 : i < 10 ? 16 + i - 2 : 256 + i - 10), &st.tr[i]); }
    if (m.lights) for (unsigned i = 0; i < st.lights; i++) { if (st.light[i].set) d->SetLight(st.light[i].index, &st.light[i].l); d->LightEnable(st.light[i].index, st.light[i].on); }
    if (m.mat) d->SetMaterial(&st.mat); if (m.vp) d->SetViewport(&st.vp); if (m.sc) d->SetScissorRect(&st.sc); for (unsigned i = 0; i < 6; i++) if (m.clip >> i & 1) d->SetClipPlane(i, st.clip[i]);
    return D3D_OK;
}
STDMETHODIMP Device::CreateStateBlock(D3DSTATEBLOCKTYPE t, IDirect3DStateBlock9 **b)
{
    G; if (!b || (unsigned)t - 1 > 2 || rec) BAD; StateBlock *s = new StateBlock(this); mask_for(s->m, t); s->Capture(); s->AddRef(); *b = s; return D3D_OK;
}

/* ---------- the window ---------- */
static const char *const prop = "x3d device";
struct Hooked { WNDPROC proc; bool wide; Device *dev; };
static LRESULT CALLBACK window_proc(HWND w, UINT m, WPARAM a, LPARAM b)
{
    Hooked *h = (Hooked *)GetPropA(w, prop); if (!h) return IsWindowUnicode(w) ? DefWindowProcW(w, m, a, b) : DefWindowProcA(w, m, a, b);
    if (h->dev) return h->dev->message(w, m, a, b);
    return h->wide ? CallWindowProcW(h->proc, w, m, a, b) : CallWindowProcA(h->proc, w, m, a, b);
}
void Device::hook(HWND w)
{
    if (!w || win == w) return; unhook(); win = w; DWORD whose = 0; GetWindowThreadProcessId(w, &whose); if (whose != GetCurrentProcessId()) return;       /* the desktop, for example */
    Hooked *h = (Hooked *)GetPropA(w, prop);
    if (!h) { h = (Hooked *)calloc(1, sizeof *h); h->wide = IsWindowUnicode(w); SetPropA(w, prop, (HANDLE)h); h->proc = (WNDPROC)(h->wide ? SetWindowLongPtrW(w, GWLP_WNDPROC, (LONG_PTR)window_proc) : SetWindowLongPtrA(w, GWLP_WNDPROC, (LONG_PTR)window_proc)); }
    h->dev = this; wide = h->wide;
}
void Device::unhook()
{
    if (!win) return; HWND w = win; win = NULL; DWORD whose = 0; GetWindowThreadProcessId(w, &whose); if (whose != GetCurrentProcessId()) return; Hooked *h = (Hooked *)GetPropA(w, prop); if (!h || h->dev != this) return;
    h->dev = NULL; if ((h->wide ? GetWindowLongPtrW(w, GWLP_WNDPROC) : GetWindowLongPtrA(w, GWLP_WNDPROC)) != (LONG_PTR)window_proc) return;        /* the program has put another one before it: it stays and only passes on */
    if (h->wide) SetWindowLongPtrW(w, GWLP_WNDPROC, (LONG_PTR)h->proc); else SetWindowLongPtrA(w, GWLP_WNDPROC, (LONG_PTR)h->proc); RemovePropA(w, prop); free(h);
}
void Device::paint_key(HWND w)      /* the app shows the picture where it sees this colour */
{
    HDC h = ::GetDC(w); RECT r; if (!h) return; GetClientRect(w, &r); HBRUSH b = CreateSolidBrush(RGB(X3D_KEY >> 16 & 255, X3D_KEY >> 8 & 255, X3D_KEY & 255)); FillRect(h, &r, b); DeleteObject(b); ::ReleaseDC(w, h); painted = GetTickCount(); repaint = false;
}
LRESULT Device::message(HWND w, UINT m, WPARAM a, LPARAM b)
{
    if (m == WM_ERASEBKGND && shown) { repaint = true; return 1; }
    if (m == WM_ACTIVATEAPP && full && !(cp.BehaviorFlags & D3DCREATE_NOWINDOWCHANGES)) {
        if (!a && !away) { away = true; ChangeDisplaySettingsExA(NULL, NULL, NULL, 0, NULL); ShowWindow(w, SW_MINIMIZE); }
        else if (a && away) { away = false; ShowWindow(w, SW_RESTORE); place_full(); }
    }
    if (m == WM_NCCALCSIZE && full && a) return 0;
    Hooked *h = (Hooked *)GetPropA(w, prop); LRESULT r = h->wide ? CallWindowProcW(h->proc, w, m, a, b) : CallWindowProcA(h->proc, w, m, a, b);
    h = (Hooked *)GetPropA(w, prop); if (!h || h->dev != this) return r;       /* the program has ended the device meanwhile */
    if (m == WM_NCDESTROY) { RemovePropA(w, prop); free(h); win = NULL; return r; }
    if (m == WM_PAINT || m == WM_SIZE || m == WM_WINDOWPOSCHANGED || m == WM_SHOWWINDOW || m == WM_ACTIVATEAPP || m == WM_SYNCPAINT) repaint = true;
    return r;
}
void Device::place_full()
{
    DEVMODEA m; memset(&m, 0, sizeof m); m.dmSize = sizeof m; m.dmPelsWidth = fw; m.dmPelsHeight = fh; m.dmBitsPerPel = 32; m.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL;
    if (GetSystemMetrics(SM_CXSCREEN) != (int)fw || GetSystemMetrics(SM_CYSCREEN) != (int)fh) ChangeDisplaySettingsExA(NULL, &m, NULL, CDS_FULLSCREEN, NULL);
    SetWindowPos(win, HWND_TOPMOST, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), SWP_FRAMECHANGED | SWP_SHOWWINDOW | SWP_NOACTIVATE); repaint = true;      /* normally fw x fh */
}
void Device::go_full(D3DPRESENT_PARAMETERS *p)
{
    fw = p->BackBufferWidth; fh = p->BackBufferHeight;
    if (!full) { style = GetWindowLongA(win, GWL_STYLE); exstyle = GetWindowLongA(win, GWL_EXSTYLE); full = true; }
    if (wide) { SetWindowLongW(win, GWL_STYLE, (style & ~(WS_CAPTION | WS_THICKFRAME)) | WS_POPUP | WS_SYSMENU); SetWindowLongW(win, GWL_EXSTYLE, exstyle & ~(WS_EX_DLGMODALFRAME | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE)); }
    else { SetWindowLongA(win, GWL_STYLE, (style & ~(WS_CAPTION | WS_THICKFRAME)) | WS_POPUP | WS_SYSMENU); SetWindowLongA(win, GWL_EXSTYLE, exstyle & ~(WS_EX_DLGMODALFRAME | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE)); }
    away = false; place_full(); SetForegroundWindow(win);
}
void Device::leave_full()
{
    if (!full) return; full = false; ChangeDisplaySettingsExA(NULL, NULL, NULL, 0, NULL);
    if (IsWindow(win)) { if (wide) { SetWindowLongW(win, GWL_STYLE, style); SetWindowLongW(win, GWL_EXSTYLE, exstyle); } else { SetWindowLongA(win, GWL_STYLE, style); SetWindowLongA(win, GWL_EXSTYLE, exstyle); } SetWindowPos(win, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
}
HRESULT Device::show(SwapChain *c, const RECT *s, const RECT *d, HWND w, DWORD flags)
{
    uint32_t res[4] = {}; RECT r, a, b; POINT o = { 0, 0 }; if (!w) w = c->win; GetClientRect(w, &r); ClientToScreen(w, &o);
    a = s ? *s : (RECT){ 0, 0, (LONG)c->pp.BackBufferWidth, (LONG)c->pp.BackBufferHeight }; b = d ? *d : r; OffsetRect(&b, o.x, o.y);
    bool on = IsWindowVisible(w) && !IsIconic(w) && !away && b.right > b.left && b.bottom > b.top;
    if (on && (repaint || GetTickCount() - painted > 1000)) paint_key(w);
    uint32_t *p = cmd(X3D_C_PRESENT, 12); p[0] = c->back[0]->pic->handle; memcpy(p + 1, &a, 16); memcpy(p + 5, &b, 16); p[9] = (on ? X3D_SHOWN : 0) | (full ? X3D_FULL : 0);
    p[10] = c->pp.PresentationInterval == D3DPRESENT_INTERVAL_IMMEDIATE ? 0 : c->pp.PresentationInterval == D3DPRESENT_INTERVAL_TWO ? 2 : c->pp.PresentationInterval == D3DPRESENT_INTERVAL_THREE ? 3 : c->pp.PresentationInterval == D3DPRESENT_INTERVAL_FOUR ? 4 : 1; p[11] = X3D_KEY;
    send(NULL, 0, 0, 0, 0, 0, res); shown++;
    for (int i = 0; res[0] > latency && i < 2000; i++) { X3DCall q; Sleep(1); q.device = id; q.result[0] = 0; host(X3D_STATE, &q); res[0] = q.result[0]; }
    return D3D_OK;
}

/* ---------- swap chains ---------- */
SwapChain::~SwapChain() { clear(); }
void SwapChain::clear() { for (unsigned i = 0; i < backs; i++) if (back[i]) { back[i]->container = NULL; back[i]->drop(); back[i] = NULL; } backs = 0; }
void SwapChain::make(D3DPRESENT_PARAMETERS *p)
{
    win = p->hDeviceWindow ? p->hDeviceWindow : dev->cp.hFocusWindow; RECT r = { 0, 0, 640, 480 }; if (win) GetClientRect(win, &r);
    if (!p->BackBufferWidth) p->BackBufferWidth = r.right > 0 ? r.right : 8; if (!p->BackBufferHeight) p->BackBufferHeight = r.bottom > 0 ? r.bottom : 8;
    if (p->BackBufferFormat == D3DFMT_UNKNOWN) p->BackBufferFormat = D3DFMT_X8R8G8B8; if (!p->BackBufferCount) p->BackBufferCount = 1; if (p->BackBufferCount > 4) p->BackBufferCount = 4;
    pp = *p; pp.hDeviceWindow = win; clear(); backs = p->BackBufferCount;
    for (unsigned i = 0; i < backs; i++) { back[i] = dev->new_surface(p->BackBufferWidth, p->BackBufferHeight, D3DUSAGE_RENDERTARGET, p->BackBufferFormat, D3DPOOL_DEFAULT, p->MultiSampleType, p->MultiSampleQuality, p->Flags & D3DPRESENTFLAG_LOCKABLE_BACKBUFFER); back[i]->container = (IDirect3DSwapChain9Ex *)this; back[i]->hold(); }
}
STDMETHODIMP SwapChain::Present(const RECT *s, const RECT *d, HWND w, const RGNDATA *, DWORD f) { Lock g(dev); return dev->show(this, s, d, w, f); }
STDMETHODIMP SwapChain::GetLastPresentCount(UINT *n) { *n = dev->shown; return D3D_OK; }
STDMETHODIMP SwapChain::GetDisplayMode(D3DDISPLAYMODE *m) { return dev->d3d->GetAdapterDisplayMode(0, m); }
STDMETHODIMP SwapChain::GetDisplayModeEx(D3DDISPLAYMODEEX *m, D3DDISPLAYROTATION *r) { return dev->d3d->GetAdapterDisplayModeEx(0, m, r); }
STDMETHODIMP SwapChain::GetRasterStatus(D3DRASTER_STATUS *r)
{
    LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); unsigned lines = pp.BackBufferHeight + 45, l = (unsigned)((c.QuadPart % (f.QuadPart / 60)) * lines / (f.QuadPart / 60));
    r->InVBlank = l >= pp.BackBufferHeight; r->ScanLine = r->InVBlank ? 0 : l; return D3D_OK;
}
STDMETHODIMP SwapChain::GetFrontBufferData(IDirect3DSurface9 *di)
{
    Lock g(dev); Surface *d = static_cast<Surface *>(di); Pic *b = back[0]->pic; if (!d || d->pic->pool == D3DPOOL_DEFAULT || !d->pic->lockable) return D3DERR_INVALIDCALL;
    const Level &m = d->pic->lv[d->level]; unsigned w = b->w, h = b->h; POINT o = { 0, 0 }; d->pic->need(); if (d->pic->bytes != 4 || b->bytes != 4) return D3D_OK;
    if (pp.Windowed && win) ClientToScreen(win, &o); if (o.x < 0) o.x = 0; if (o.y < 0) o.y = 0; if (o.x >= (LONG)m.w || o.y >= (LONG)m.h) return D3D_OK;
    if (w > m.w - o.x) w = m.w - o.x; if (h > m.h - o.y) h = m.h - o.y; D3DBOX x = { 0, 0, w, h, 0, 1 };
    dev->read(b->handle, 0, x, d->pic->at(d->face, d->level, o.x, o.y, 0), w * 4, h, m.pitch, m.slice); return D3D_OK;
}

/* ---------- the device: beginning and end ---------- */
Device::Device(D3D *d, bool e, UINT a, D3DDEVTYPE t, HWND w, DWORD f) : d3d(d), ex(e)
{
    memset(&st, 0, sizeof st); cp.AdapterOrdinal = a; cp.DeviceType = t; cp.hFocusWindow = w; cp.BehaviorFlags = f; many = f & D3DCREATE_MULTITHREADED; InitializeCriticalSection(&cs); d->AddRef();
    buf = cur = (uint32_t *)_aligned_malloc(STREAM_WORDS * 4, 64); end = buf + STREAM_WORDS; X3DCall c; memset(&c, 0, sizeof c); host(X3D_HELLO, &c); id = c.result[2];
#if defined(__i386__) || defined(__x86_64__)
    if (!(f & D3DCREATE_FPU_PRESERVE)) { WORD k; __asm__ volatile("fnstcw %0" : "=m"(k)); k = (k & ~0xf3f) | 0x3f; __asm__ volatile("fldcw %0" : : "m"(k)); }      /* as Direct3D 9 does: numbers with single precision */
#endif
}
HRESULT Device::start(D3DPRESENT_PARAMETERS *p)
{
    Lock l(this); if (rec) { rec->drop(); rec = NULL; }
    for (unsigned i = 0; i < 4; i++) put_surface(rt[i], (Surface *)NULL); put_surface(ds, (Surface *)NULL); if (auto_ds) { auto_ds->drop(); auto_ds = NULL; }
    for (unsigned i = 0; i < SAMPLERS; i++) if (st.tex[i]) tex_of(st.tex[i])->pic.bound = 0; bool keep = ex && chain; if (!keep) { state_free(st); tex_new = 0; } scene = false;
    HWND w = p->hDeviceWindow ? p->hDeviceWindow : cp.hFocusWindow; hook(w);
    if (!p->Windowed && w) { if (!p->BackBufferWidth || !p->BackBufferHeight) { D3DDISPLAYMODE m; d3d->GetAdapterDisplayMode(0, &m); p->BackBufferWidth = m.Width; p->BackBufferHeight = m.Height; } go_full(p); } else leave_full();
    if (!chain) { chain = new SwapChain(this, false); chain->hold(); } chain->make(p);
    if (p->EnableAutoDepthStencil) { auto_ds = new_surface(p->BackBufferWidth, p->BackBufferHeight, D3DUSAGE_DEPTHSTENCIL, p->AutoDepthStencilFormat, D3DPOOL_DEFAULT, p->MultiSampleType, p->MultiSampleQuality, false); auto_ds->hold(); }
    if (!keep) { cmd(X3D_C_RESET, 0); state_defaults(st, p->EnableAutoDepthStencil); if (p->EnableAutoDepthStencil) cmd2(X3D_C_RS, D3DRS_ZENABLE, 1); } else { for (unsigned i = 0; i < 4; i++) cmd3(X3D_C_RT, i, 0, 0); cmd2(X3D_C_DS, 0, 0); } float lo = keep ? st.vp.MinZ : 0, hi = keep ? st.vp.MaxZ : 1; set_rt(0, chain->back[0]); set_ds(auto_ds); if (keep) { D3DVIEWPORT9 v = st.vp; v.MinZ = lo; v.MaxZ = hi; SetViewport(&v); } repaint = true; flush(); return D3D_OK;
}
void Device::stop()
{
    dying = true; { Lock l(this); if (rec) { rec->drop(); rec = NULL; } leave_full(); unhook(); state_free(st); for (unsigned i = 0; i < 4; i++) put_surface(rt[i], (Surface *)NULL); put_surface(ds, (Surface *)NULL); if (auto_ds) auto_ds->drop();
        for (unsigned i = 0; i < nfvfs; i++) fvfs[i]->drop(); chain->clear(); chain->drop(); cmd(X3D_C_END, 0); flush(); }
    if (cursor) DestroyCursor(cursor); free(fvfs); free(spare); _aligned_free(buf); DeleteCriticalSection(&cs); d3d->Release(); delete this;
}
STDMETHODIMP_(ULONG) Device::Release() { LONG r = InterlockedDecrement(&ref); if (!r && !dying) stop(); return r < 0 ? 0 : r; }
STDMETHODIMP Device::QueryInterface(REFIID r, void **o)
{
    if (!o) return E_POINTER; if (IsEqualGUID(r, IID_IUnknown) || IsEqualGUID(r, IID_IDirect3DDevice9) || (ex && IsEqualGUID(r, IID_IDirect3DDevice9Ex))) { *o = (IDirect3DDevice9Ex *)this; AddRef(); return S_OK; }
    *o = NULL; return E_NOINTERFACE;
}
STDMETHODIMP Device::Reset(D3DPRESENT_PARAMETERS *p) { if (!p) return D3DERR_INVALIDCALL; HRESULT hr = start(p); note("draws %ux%u now, %s", p->BackBufferWidth, p->BackBufferHeight, p->Windowed ? "in a window" : "on the whole screen"); return hr; }
STDMETHODIMP Device::CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS *p, IDirect3DSwapChain9 **c) { G; if (!p || !c || !p->Windowed || full) BAD; SwapChain *s = new SwapChain(this, true); s->make(p); s->AddRef(); *c = s; return D3D_OK; }
STDMETHODIMP Device::SetCursorProperties(UINT x, UINT y, IDirect3DSurface9 *si)
{
    G; Surface *s = static_cast<Surface *>(si); if (!s || s->pic->fmt != D3DFMT_A8R8G8B8) BAD; const Level &l = s->pic->lv[s->level]; if (l.w & (l.w - 1) || l.h & (l.h - 1) || l.w > (unsigned)GetSystemMetrics(SM_CXSCREEN) || l.h > (unsigned)GetSystemMetrics(SM_CYSCREEN)) BAD; D3DLOCKED_RECT r; if (FAILED(s->LockRect(&r, NULL, D3DLOCK_READONLY))) return D3D_OK;
    BITMAPV5HEADER h; memset(&h, 0, sizeof h); h.bV5Size = sizeof h; h.bV5Width = l.w; h.bV5Height = -(LONG)l.h; h.bV5Planes = 1; h.bV5BitCount = 32; h.bV5Compression = BI_BITFIELDS; h.bV5RedMask = 0xff0000; h.bV5GreenMask = 0xff00; h.bV5BlueMask = 0xff; h.bV5AlphaMask = 0xff000000;
    void *bits; HDC dc = ::GetDC(NULL); HBITMAP c = CreateDIBSection(dc, (BITMAPINFO *)&h, DIB_RGB_COLORS, &bits, NULL, 0), m = CreateBitmap(l.w, l.h, 1, 1, NULL); ::ReleaseDC(NULL, dc);
    for (unsigned i = 0; i < l.h; i++) memcpy((char *)bits + i * l.w * 4, (char *)r.pBits + i * r.Pitch, l.w * 4); s->UnlockRect();
    ICONINFO i = { FALSE, x, y, m, c }; HCURSOR n = CreateIconIndirect(&i), o = cursor; cursor = n; if (cursor_on) ::SetCursor(n); if (o) DestroyCursor(o); DeleteObject(c); DeleteObject(m); return D3D_OK;
}

/* ---------- what the graphics card can do ---------- */
STDMETHODIMP D3D::QueryInterface(REFIID r, void **o)
{
    if (!o) return E_POINTER; if (IsEqualGUID(r, IID_IUnknown) || IsEqualGUID(r, IID_IDirect3D9) || (ex && IsEqualGUID(r, IID_IDirect3D9Ex))) { *o = (IDirect3D9Ex *)this; AddRef(); return S_OK; }
    *o = NULL; return E_NOINTERFACE;
}
STDMETHODIMP D3D::GetAdapterIdentifier(UINT a, DWORD, D3DADAPTER_IDENTIFIER9 *i)
{
    if (a || !i) BAD; memset(i, 0, sizeof *i); strcpy(i->Driver, "aticfx32.dll"); strcpy(i->Description, "ATI Radeon HD 4800 Series"); strcpy(i->DeviceName, "\\\\.\\DISPLAY1");
    i->DriverVersion.HighPart = 8 << 16 | 17; i->DriverVersion.LowPart = 10 << 16 | 1404; i->VendorId = 0x1002; i->DeviceId = 0x9440; i->SubSysId = 0x05021002; i->WHQLLevel = 1;
    static const GUID g = { 0xd7b71ee2, 0xd700, 0x11cf, { 0x86, 0x77, 0x55, 0xa1, 0xbe, 0xc2, 0xda, 0x35 } }; i->DeviceIdentifier = g; return D3D_OK;
}
struct Mode { unsigned w, h, hz; }; static Mode *modes; static unsigned nmodes;
static void read_modes()
{
    if (modes) return; DEVMODEA m; m.dmSize = sizeof m; m.dmDriverExtra = 0;
    for (DWORD i = 0; EnumDisplaySettingsExA(NULL, i, &m, 0); i++) {
        if (m.dmBitsPerPel != 32 || m.dmPelsWidth < 640) continue; unsigned hz = m.dmDisplayFrequency > 1 ? m.dmDisplayFrequency : 60, k = 0; for (; k < nmodes; k++) if (modes[k].w == m.dmPelsWidth && modes[k].h == m.dmPelsHeight && modes[k].hz == hz) break; if (k < nmodes) continue;
        modes = (Mode *)realloc(modes, (nmodes + 1) * sizeof *modes); for (k = nmodes++; k && (modes[k - 1].w > m.dmPelsWidth || (modes[k - 1].w == m.dmPelsWidth && (modes[k - 1].h > m.dmPelsHeight || (modes[k - 1].h == m.dmPelsHeight && modes[k - 1].hz > hz)))); k--) modes[k] = modes[k - 1];
        modes[k].w = m.dmPelsWidth; modes[k].h = m.dmPelsHeight; modes[k].hz = hz;
    }
    if (!modes) { modes = (Mode *)calloc(1, sizeof *modes); modes->w = GetSystemMetrics(SM_CXSCREEN); modes->h = GetSystemMetrics(SM_CYSCREEN); modes->hz = 60; nmodes = 1; }
}
static bool screen_format(D3DFORMAT f) { return f == D3DFMT_X8R8G8B8 || f == D3DFMT_R5G6B5; }
STDMETHODIMP_(UINT) D3D::GetAdapterModeCount(UINT a, D3DFORMAT f) { if (a || !screen_format(f)) return 0; read_modes(); return nmodes; }
STDMETHODIMP D3D::EnumAdapterModes(UINT a, D3DFORMAT f, UINT n, D3DDISPLAYMODE *m) { if (a || !m || !screen_format(f)) BAD; read_modes(); if (n >= nmodes) BAD; m->Width = modes[n].w; m->Height = modes[n].h; m->RefreshRate = modes[n].hz; m->Format = f; return D3D_OK; }
STDMETHODIMP D3D::GetAdapterDisplayMode(UINT a, D3DDISPLAYMODE *m)
{
    if (a || !m) BAD; DEVMODEA d; memset(&d, 0, sizeof d); d.dmSize = sizeof d; m->Width = GetSystemMetrics(SM_CXSCREEN); m->Height = GetSystemMetrics(SM_CYSCREEN); m->RefreshRate = 60; m->Format = D3DFMT_X8R8G8B8;
    if (EnumDisplaySettingsExA(NULL, ENUM_CURRENT_SETTINGS, &d, 0) && d.dmPelsWidth) { m->Width = d.dmPelsWidth; m->Height = d.dmPelsHeight; if (d.dmDisplayFrequency > 1) m->RefreshRate = d.dmDisplayFrequency; } return D3D_OK;
}
STDMETHODIMP D3D::EnumAdapterModesEx(UINT a, const D3DDISPLAYMODEFILTER *f, UINT n, D3DDISPLAYMODEEX *m)
{
    D3DDISPLAYMODE o; HRESULT hr = EnumAdapterModes(a, f ? f->Format : D3DFMT_X8R8G8B8, n, &o); if (FAILED(hr)) return hr; m->Size = sizeof *m; m->Width = o.Width; m->Height = o.Height; m->RefreshRate = o.RefreshRate; m->Format = o.Format; m->ScanLineOrdering = D3DSCANLINEORDERING_PROGRESSIVE; return D3D_OK;
}
STDMETHODIMP D3D::GetAdapterDisplayModeEx(UINT a, D3DDISPLAYMODEEX *m, D3DDISPLAYROTATION *r)
{
    D3DDISPLAYMODE o; HRESULT hr = GetAdapterDisplayMode(a, &o); if (FAILED(hr)) return hr; if (m) { m->Size = sizeof *m; m->Width = o.Width; m->Height = o.Height; m->RefreshRate = o.RefreshRate; m->Format = o.Format; m->ScanLineOrdering = D3DSCANLINEORDERING_PROGRESSIVE; } if (r) *r = D3DDISPLAYROTATION_IDENTITY; return D3D_OK;
}
STDMETHODIMP D3D::CheckDeviceType(UINT a, D3DDEVTYPE t, D3DFORMAT d, D3DFORMAT b, BOOL w)
{
    if (a) BAD; if (t != D3DDEVTYPE_HAL || !(screen_format(d) || (w && d == D3DFMT_X1R5G5B5))) return D3DERR_NOTAVAILABLE; if (b == D3DFMT_UNKNOWN && w) b = d;
    if (!w && !(d == b || (d == D3DFMT_X8R8G8B8 && b == D3DFMT_A8R8G8B8))) return D3DERR_NOTAVAILABLE;       /* the whole screen has to be the same */
    return b == D3DFMT_X8R8G8B8 || b == D3DFMT_A8R8G8B8 || b == D3DFMT_R5G6B5 || b == D3DFMT_X1R5G5B5 || b == D3DFMT_A1R5G5B5 || b == D3DFMT_A2R10G10B10 ? D3D_OK : D3DERR_NOTAVAILABLE;
}
STDMETHODIMP D3D::CheckDeviceFormat(UINT a, D3DDEVTYPE t, D3DFORMAT m, DWORD u, D3DRESOURCETYPE r, D3DFORMAT f)
{
    if (a || m == D3DFMT_UNKNOWN) BAD; if (t != D3DDEVTYPE_HAL || !(screen_format(m) || m == D3DFMT_X1R5G5B5 || m == D3DFMT_A2R10G10B10)) return D3DERR_NOTAVAILABLE; unsigned use = fmt_use(f);
    if (r == D3DRTYPE_VERTEXBUFFER || r == D3DRTYPE_INDEXBUFFER) return f == D3DFMT_VERTEXDATA || f == D3DFMT_INDEX16 || f == D3DFMT_INDEX32 ? D3D_OK : D3DERR_NOTAVAILABLE;
    if (is_depth(f)) {
        bool surface = f == D3DFMT_D16 || f == D3DFMT_D24S8 || f == D3DFMT_D24X8 || f == D3DFMT_D16_LOCKABLE || f == D3DFMT_D32F_LOCKABLE, texture = f == D3DFMT_D16 || f == D3DFMT_D24S8 || f == D3DFMT_D24X8 || f == FCC('I', 'N', 'T', 'Z');
        if (u & (D3DUSAGE_RENDERTARGET | D3DUSAGE_AUTOGENMIPMAP | D3DUSAGE_QUERY_SRGBREAD | D3DUSAGE_QUERY_SRGBWRITE)) return D3DERR_NOTAVAILABLE; return (r == D3DRTYPE_SURFACE ? surface : r == D3DRTYPE_TEXTURE ? texture : false) ? D3D_OK : D3DERR_NOTAVAILABLE;
    }
    if (!(use & 1) || (u & D3DUSAGE_DEPTHSTENCIL)) return D3DERR_NOTAVAILABLE;
    if ((u & D3DUSAGE_RENDERTARGET) && (!(use & 2) || r == D3DRTYPE_VOLUMETEXTURE)) return D3DERR_NOTAVAILABLE;
    if ((r == D3DRTYPE_CUBETEXTURE || r == D3DRTYPE_VOLUMETEXTURE) && !(use & 8)) return D3DERR_NOTAVAILABLE;
    if (u & D3DUSAGE_QUERY_LEGACYBUMPMAP) { if (f != D3DFMT_V8U8 && f != D3DFMT_L6V5U5 && f != D3DFMT_X8L8V8U8 && f != D3DFMT_Q8W8V8U8 && f != D3DFMT_V16U16) return D3DERR_NOTAVAILABLE; }
    bool srgb = f == D3DFMT_A8R8G8B8 || f == D3DFMT_X8R8G8B8 || f == D3DFMT_A8B8G8R8 || f == D3DFMT_X8B8G8R8 || f == D3DFMT_DXT1 || f == D3DFMT_DXT2 || f == D3DFMT_DXT3 || f == D3DFMT_DXT4 || f == D3DFMT_DXT5;
    if ((u & D3DUSAGE_QUERY_SRGBREAD) && !srgb && f != D3DFMT_L8 && f != D3DFMT_A8L8) return D3DERR_NOTAVAILABLE; if ((u & D3DUSAGE_QUERY_SRGBWRITE) && (!srgb || !(use & 2))) return D3DERR_NOTAVAILABLE;
    if ((u & D3DUSAGE_AUTOGENMIPMAP) && r == D3DRTYPE_VOLUMETEXTURE) return D3DERR_NOTAVAILABLE; if ((u & D3DUSAGE_AUTOGENMIPMAP) && !(use & 2)) return D3DOK_NOAUTOGEN; return D3D_OK;
}
STDMETHODIMP D3D::CheckDeviceMultiSampleType(UINT a, D3DDEVTYPE, D3DFORMAT f, BOOL, D3DMULTISAMPLE_TYPE m, DWORD *q)
{
    if (a || f == D3DFMT_UNKNOWN || (unsigned)m > 16) BAD; if (q) *q = 1; if (!(fmt_use(f) & 2) && !is_depth(f)) return D3DERR_NOTAVAILABLE;
    return (unsigned)m < 3 || m == D3DMULTISAMPLE_4_SAMPLES ? D3D_OK : D3DERR_NOTAVAILABLE;
}
STDMETHODIMP D3D::GetDeviceCaps(UINT a, D3DDEVTYPE t, D3DCAPS9 *c)
{
    if (a || !c) BAD; memset(c, 0, sizeof *c); const DWORD filt = D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MINFANISOTROPIC | D3DPTFILTERCAPS_MIPFPOINT | D3DPTFILTERCAPS_MIPFLINEAR | D3DPTFILTERCAPS_MAGFPOINT | D3DPTFILTERCAPS_MAGFLINEAR;
    const DWORD addr = D3DPTADDRESSCAPS_WRAP | D3DPTADDRESSCAPS_MIRROR | D3DPTADDRESSCAPS_CLAMP | D3DPTADDRESSCAPS_BORDER | D3DPTADDRESSCAPS_INDEPENDENTUV | D3DPTADDRESSCAPS_MIRRORONCE;
    c->DeviceType = t; c->Caps = D3DCAPS_READ_SCANLINE; c->Caps2 = D3DCAPS2_CANAUTOGENMIPMAP | D3DCAPS2_DYNAMICTEXTURES | D3DCAPS2_FULLSCREENGAMMA; if (ex) c->Caps2 |= D3DCAPS2_CANSHARERESOURCE;
    c->Caps3 = D3DCAPS3_ALPHA_FULLSCREEN_FLIP_OR_DISCARD | D3DCAPS3_COPY_TO_VIDMEM | D3DCAPS3_COPY_TO_SYSTEMMEM | D3DCAPS3_LINEAR_TO_SRGB_PRESENTATION; c->PresentationIntervals = D3DPRESENT_INTERVAL_IMMEDIATE | D3DPRESENT_INTERVAL_ONE | D3DPRESENT_INTERVAL_TWO | D3DPRESENT_INTERVAL_THREE | D3DPRESENT_INTERVAL_FOUR;
    c->CursorCaps = D3DCURSORCAPS_COLOR; c->DevCaps = D3DDEVCAPS_EXECUTESYSTEMMEMORY | D3DDEVCAPS_EXECUTEVIDEOMEMORY | D3DDEVCAPS_TLVERTEXSYSTEMMEMORY | D3DDEVCAPS_TLVERTEXVIDEOMEMORY | D3DDEVCAPS_TEXTUREVIDEOMEMORY | D3DDEVCAPS_DRAWPRIMTLVERTEX | D3DDEVCAPS_CANRENDERAFTERFLIP | D3DDEVCAPS_TEXTURENONLOCALVIDMEM | D3DDEVCAPS_DRAWPRIMITIVES2 | D3DDEVCAPS_DRAWPRIMITIVES2EX | D3DDEVCAPS_HWTRANSFORMANDLIGHT | D3DDEVCAPS_CANBLTSYSTONONLOCAL | D3DDEVCAPS_HWRASTERIZATION | D3DDEVCAPS_PUREDEVICE;
    c->PrimitiveMiscCaps = D3DPMISCCAPS_MASKZ | D3DPMISCCAPS_CULLNONE | D3DPMISCCAPS_CULLCW | D3DPMISCCAPS_CULLCCW | D3DPMISCCAPS_COLORWRITEENABLE | D3DPMISCCAPS_CLIPPLANESCALEDPOINTS | D3DPMISCCAPS_CLIPTLVERTS | D3DPMISCCAPS_TSSARGTEMP | D3DPMISCCAPS_BLENDOP | D3DPMISCCAPS_INDEPENDENTWRITEMASKS | D3DPMISCCAPS_PERSTAGECONSTANT | D3DPMISCCAPS_FOGANDSPECULARALPHA | D3DPMISCCAPS_SEPARATEALPHABLEND | D3DPMISCCAPS_MRTINDEPENDENTBITDEPTHS | D3DPMISCCAPS_MRTPOSTPIXELSHADERBLENDING | D3DPMISCCAPS_FOGVERTEXCLAMPED;
    c->RasterCaps = D3DPRASTERCAPS_DITHER | D3DPRASTERCAPS_ZTEST | D3DPRASTERCAPS_FOGVERTEX | D3DPRASTERCAPS_FOGTABLE | D3DPRASTERCAPS_MIPMAPLODBIAS | D3DPRASTERCAPS_ZFOG | D3DPRASTERCAPS_FOGRANGE | D3DPRASTERCAPS_ANISOTROPY | D3DPRASTERCAPS_WFOG | D3DPRASTERCAPS_SCISSORTEST | D3DPRASTERCAPS_SLOPESCALEDEPTHBIAS | D3DPRASTERCAPS_DEPTHBIAS | D3DPRASTERCAPS_MULTISAMPLE_TOGGLE | D3DPRASTERCAPS_COLORPERSPECTIVE;
    c->ZCmpCaps = c->AlphaCmpCaps = 0xff; c->SrcBlendCaps = c->DestBlendCaps = D3DPBLENDCAPS_ZERO | D3DPBLENDCAPS_ONE | D3DPBLENDCAPS_SRCCOLOR | D3DPBLENDCAPS_INVSRCCOLOR | D3DPBLENDCAPS_SRCALPHA | D3DPBLENDCAPS_INVSRCALPHA | D3DPBLENDCAPS_DESTALPHA | D3DPBLENDCAPS_INVDESTALPHA | D3DPBLENDCAPS_DESTCOLOR | D3DPBLENDCAPS_INVDESTCOLOR | D3DPBLENDCAPS_SRCALPHASAT | D3DPBLENDCAPS_BOTHINVSRCALPHA | D3DPBLENDCAPS_BLENDFACTOR;
    c->ShadeCaps = D3DPSHADECAPS_COLORGOURAUDRGB | D3DPSHADECAPS_SPECULARGOURAUDRGB | D3DPSHADECAPS_ALPHAGOURAUDBLEND | D3DPSHADECAPS_FOGGOURAUD;
    c->TextureCaps = D3DPTEXTURECAPS_PERSPECTIVE | D3DPTEXTURECAPS_ALPHA | D3DPTEXTURECAPS_TEXREPEATNOTSCALEDBYSIZE | D3DPTEXTURECAPS_PROJECTED | D3DPTEXTURECAPS_CUBEMAP | D3DPTEXTURECAPS_VOLUMEMAP | D3DPTEXTURECAPS_MIPMAP | D3DPTEXTURECAPS_MIPVOLUMEMAP | D3DPTEXTURECAPS_MIPCUBEMAP;
    c->TextureFilterCaps = c->CubeTextureFilterCaps = c->VolumeTextureFilterCaps = filt; c->TextureAddressCaps = c->VolumeTextureAddressCaps = addr; c->LineCaps = D3DLINECAPS_TEXTURE | D3DLINECAPS_ZTEST | D3DLINECAPS_BLEND | D3DLINECAPS_ALPHACMP | D3DLINECAPS_FOG;
    c->MaxTextureWidth = c->MaxTextureHeight = 8192; c->MaxVolumeExtent = 2048; c->MaxTextureRepeat = 8192; c->MaxTextureAspectRatio = 8192; c->MaxAnisotropy = 16; c->MaxVertexW = 1e10f; c->GuardBandLeft = c->GuardBandTop = -32768; c->GuardBandRight = c->GuardBandBottom = 32768;
    c->StencilCaps = D3DSTENCILCAPS_KEEP | D3DSTENCILCAPS_ZERO | D3DSTENCILCAPS_REPLACE | D3DSTENCILCAPS_INCRSAT | D3DSTENCILCAPS_DECRSAT | D3DSTENCILCAPS_INVERT | D3DSTENCILCAPS_INCR | D3DSTENCILCAPS_DECR | D3DSTENCILCAPS_TWOSIDED; c->FVFCaps = D3DFVFCAPS_PSIZE | 8;
    c->TextureOpCaps = 0x3feffff & ~(D3DTEXOPCAPS_PREMODULATE); c->MaxTextureBlendStages = c->MaxSimultaneousTextures = 8;
    c->VertexProcessingCaps = D3DVTXPCAPS_TEXGEN | D3DVTXPCAPS_MATERIALSOURCE7 | D3DVTXPCAPS_DIRECTIONALLIGHTS | D3DVTXPCAPS_POSITIONALLIGHTS | D3DVTXPCAPS_LOCALVIEWER | D3DVTXPCAPS_TEXGEN_SPHEREMAP; c->MaxActiveLights = 8; c->MaxUserClipPlanes = 6; c->MaxVertexBlendMatrices = 4; c->MaxVertexBlendMatrixIndex = 37;
    c->MaxPointSize = 256; c->MaxPrimitiveCount = 0xffffff; c->MaxVertexIndex = 0xffffff; c->MaxStreams = 16; c->MaxStreamStride = 508; c->VertexShaderVersion = D3DVS_VERSION(3, 0); c->MaxVertexShaderConst = 256; c->PixelShaderVersion = D3DPS_VERSION(3, 0); c->PixelShader1xMaxValue = 1024;
    c->DevCaps2 = D3DDEVCAPS2_STREAMOFFSET | D3DDEVCAPS2_CAN_STRETCHRECT_FROM_TEXTURES | D3DDEVCAPS2_VERTEXELEMENTSCANSHARESTREAMOFFSET; c->NumberOfAdaptersInGroup = 1;
    c->DeclTypes = D3DDTCAPS_UBYTE4 | D3DDTCAPS_UBYTE4N | D3DDTCAPS_SHORT2N | D3DDTCAPS_SHORT4N | D3DDTCAPS_USHORT2N | D3DDTCAPS_USHORT4N | D3DDTCAPS_FLOAT16_2 | D3DDTCAPS_FLOAT16_4; c->NumSimultaneousRTs = 4;
    c->StretchRectFilterCaps = D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MAGFPOINT | D3DPTFILTERCAPS_MAGFLINEAR; c->VS20Caps.Caps = D3DVS20CAPS_PREDICATION; c->VS20Caps.DynamicFlowControlDepth = 24; c->VS20Caps.NumTemps = 32; c->VS20Caps.StaticFlowControlDepth = 4;
    c->PS20Caps.Caps = D3DPS20CAPS_ARBITRARYSWIZZLE | D3DPS20CAPS_GRADIENTINSTRUCTIONS | D3DPS20CAPS_PREDICATION | D3DPS20CAPS_NODEPENDENTREADLIMIT | D3DPS20CAPS_NOTEXINSTRUCTIONLIMIT; c->PS20Caps.DynamicFlowControlDepth = 24; c->PS20Caps.NumTemps = 32; c->PS20Caps.StaticFlowControlDepth = 4; c->PS20Caps.NumInstructionSlots = 512;
    c->VertexTextureFilterCaps = D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MIPFPOINT | D3DPTFILTERCAPS_MAGFPOINT | D3DPTFILTERCAPS_MAGFLINEAR; c->MaxVShaderInstructionsExecuted = c->MaxPShaderInstructionsExecuted = 65535; c->MaxVertexShader30InstructionSlots = c->MaxPixelShader30InstructionSlots = 32768; return D3D_OK;
}
STDMETHODIMP D3D::CreateDeviceEx(UINT a, D3DDEVTYPE t, HWND w, DWORD f, D3DPRESENT_PARAMETERS *p, D3DDISPLAYMODEEX *, IDirect3DDevice9Ex **d)
{
    if (a || !p || !d) BAD; *d = NULL; if (t != D3DDEVTYPE_HAL) return D3DERR_NOTAVAILABLE; Device *o = new Device(this, ex, a, t, w, f); HRESULT hr = o->start(p); if (FAILED(hr)) { o->Release(); return hr; }
    say("device %u: %ux%u, %s", o->id, p->BackBufferWidth, p->BackBufferHeight, p->Windowed ? "window" : "full screen"); note("draws %ux%u, %s, format %u, depth %u, smoothing %u, waits %lx", p->BackBufferWidth, p->BackBufferHeight, p->Windowed ? "in a window" : "on the whole screen", p->BackBufferFormat, p->EnableAutoDepthStencil ? p->AutoDepthStencilFormat : 0, p->MultiSampleType, (unsigned long)p->PresentationInterval); *d = o; return D3D_OK;
}
STDMETHODIMP D3D::CreateDevice(UINT a, D3DDEVTYPE t, HWND w, DWORD f, D3DPRESENT_PARAMETERS *p, IDirect3DDevice9 **d) { return CreateDeviceEx(a, t, w, f, p, NULL, (IDirect3DDevice9Ex **)d); }

/* ---------- what programs call first ---------- */
static bool here()      /* is this the virtual machine of the app? */
{
    static int yes = -1; if (yes >= 0) return yes; char s[8]; log_on = GetEnvironmentVariableA("X3D_LOG", s, sizeof s) != 0;
    X3DCall c; memset(&c, 0, sizeof c); c.id = 1; host(X3D_HELLO, &c); yes = c.result[0] == X3D_ANSWER && c.result[1] >= X3D_VERSION; say(yes ? "the app draws" : "not in the virtual machine of the app"); if (yes) notes_begin(); return yes;
}
static FARPROC system_one(const char *name)
{
    static HMODULE m; if (!m) { char p[MAX_PATH + 16]; GetSystemDirectoryA(p, MAX_PATH); strcat(p, "\\d3d9.dll"); m = LoadLibraryA(p); HMODULE me; GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)system_one, &me); if (m == me) m = NULL; }
    return m ? GetProcAddress(m, name) : NULL;
}
extern "C" {
__declspec(dllexport) IDirect3D9 *WINAPI Direct3DCreate9(UINT v) { if (here()) return new D3D(false); typedef IDirect3D9 *(WINAPI *F)(UINT); F f = (F)system_one("Direct3DCreate9"); return f ? f(v) : NULL; }
__declspec(dllexport) HRESULT WINAPI Direct3DCreate9Ex(UINT v, IDirect3D9Ex **o) { if (here()) { *o = new D3D(true); return D3D_OK; } typedef HRESULT (WINAPI *F)(UINT, IDirect3D9Ex **); F f = (F)system_one("Direct3DCreate9Ex"); return f ? f(v, o) : D3DERR_NOTAVAILABLE; }
__declspec(dllexport) int WINAPI D3DPERF_BeginEvent(D3DCOLOR, LPCWSTR) { return 0; }
__declspec(dllexport) int WINAPI D3DPERF_EndEvent(void) { return 0; }
__declspec(dllexport) DWORD WINAPI D3DPERF_GetStatus(void) { return 0; }
__declspec(dllexport) BOOL WINAPI D3DPERF_QueryRepeatFrame(void) { return FALSE; }
__declspec(dllexport) void WINAPI D3DPERF_SetMarker(D3DCOLOR, LPCWSTR) { }
__declspec(dllexport) void WINAPI D3DPERF_SetOptions(DWORD) { }
__declspec(dllexport) void WINAPI D3DPERF_SetRegion(D3DCOLOR, LPCWSTR) { }
__declspec(dllexport) void WINAPI DebugSetMute(void) { }
__declspec(dllexport) int WINAPI DebugSetLevel(void) { return 0; }
/* The shader validator: everything is right */
struct Validator { const void *const *v; };
static HRESULT WINAPI val_qi(void *, REFIID, void **) { return E_NOINTERFACE; } static ULONG WINAPI val_ref(void *) { return 1; } static HRESULT WINAPI val_begin(void *, void *, void *, ULONG) { return S_OK; } static HRESULT WINAPI val_ins(void *, const char *, UINT, const DWORD *, UINT) { return S_OK; } static HRESULT WINAPI val_end(void *) { return S_OK; }
static const void *const val_t[] = { (void *)val_qi, (void *)val_ref, (void *)val_ref, (void *)val_begin, (void *)val_ins, (void *)val_end }; static Validator val = { val_t };
__declspec(dllexport) void *WINAPI Direct3DShaderValidatorCreate9(void) { return &val; }
}
