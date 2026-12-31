/* Draws for the Direct3D 9 programs in Linux, see host.h and proto.h */
#include "compat/force.h"
#include <d3d11_1.h>
#include <dxgi1_2.h>
#include <d3d9.h>
#include <d3dhal.h>
#include <stdio.h>
#include <math.h>
#include <unordered_map>
#include <map>
#include <vector>
#include <deque>
template<class A, class B> static inline auto max(A a, B b) -> decltype(a + b) { return a > b ? a : b; } template<class A, class B> static inline auto min(A a, B b) -> decltype(a + b) { return a < b ? a : b; }
#include "ShaderConv.h"
#include "proto.h"
#include "host.h"
#include "dxbc.h"
#include "fixed.h"

void (*x3dh_ready)(void); void (*x3dh_say)(const char *text); int (*x3dh_room)(uint32_t mb);
static void say(const char *f, ...) { char s[600]; va_list v; va_start(v, f); vsnprintf(s, sizeof s, f, v); va_end(v); if (x3dh_say) x3dh_say(s); else { fprintf(stderr, "x3d: %s\n", s); fflush(stderr); } }
#define ONCE(...) do { static int once_; if (once_++ < 3) say(__VA_ARGS__); } while (0)
void x9_bad(const char *file, int line) { const char *b = strrchr(file, '/'); ONCE("converter: %s line %d", b ? b + 1 : file, line); }
template<class T> static inline void drop(T *&p) { if (p) { p->Release(); p = NULL; } }
static ID3D11Device *dev; static ID3D11DeviceContext *ctx; static ID3D11DeviceContext1 *ctx1;
static ShaderConv::ShaderConverterAPI conv;

#ifdef X3D_DEBUG
#include <d3d11sdklayers.h>
static ID3D11InfoQueue *info_queue; static void complaints(const char *where)
{
    if (!info_queue) return; static std::map<int, int> seen; UINT64 n = info_queue->GetNumStoredMessages(); for (UINT64 i = 0; i < n; i++) { SIZE_T len = 0; info_queue->GetMessage(i, NULL, &len); D3D11_MESSAGE *m = (D3D11_MESSAGE *)malloc(len + 1); if (m && SUCCEEDED(info_queue->GetMessage(i, m, &len)) && m->Severity <= D3D11_MESSAGE_SEVERITY_WARNING && seen[m->ID]++ < 4) say("DIRECT3D %s, %s %d: %.500s", where, m->Severity == D3D11_MESSAGE_SEVERITY_WARNING ? "warning" : "ERROR", (int)m->ID, m->pDescription); free(m); } info_queue->ClearStoredMessages();
}
#else
#define complaints(where) ((void)0)
#endif

/* ---------- Formats ---------- */
enum { CV_NONE, CV_565, CV_1555, CV_X555, CV_4444, CV_X444, CV_AL8, CV_AL4, CV_XBGR, CV_A2RGB, CV_LUV5, CV_LUV8, CV_ATI2 };
struct Fmt { DWORD f; uint8_t bytes, block, out, conv, swz; DXGI_FORMAT res, view, srgb, depth; };       /* bytes: of a dot (or a block of 4 x 4) in the stream; out: in the texture */
#define F_(x) DXGI_FORMAT_##x
static const Fmt formats[] = {
    { D3DFMT_A8R8G8B8, 4, 1, 4, 0, 0, F_(B8G8R8A8_TYPELESS), F_(B8G8R8A8_UNORM), F_(B8G8R8A8_UNORM_SRGB) }, { D3DFMT_X8R8G8B8, 4, 1, 4, 0, 0, F_(B8G8R8X8_TYPELESS), F_(B8G8R8X8_UNORM), F_(B8G8R8X8_UNORM_SRGB) },
    { D3DFMT_A8B8G8R8, 4, 1, 4, 0, 0, F_(R8G8B8A8_TYPELESS), F_(R8G8B8A8_UNORM), F_(R8G8B8A8_UNORM_SRGB) }, { D3DFMT_X8B8G8R8, 4, 1, 4, CV_XBGR, 0, F_(R8G8B8A8_TYPELESS), F_(R8G8B8A8_UNORM), F_(R8G8B8A8_UNORM_SRGB) },
    { D3DFMT_R5G6B5, 2, 1, 4, CV_565, 0, F_(B8G8R8X8_TYPELESS), F_(B8G8R8X8_UNORM), F_(B8G8R8X8_UNORM_SRGB) }, { D3DFMT_A1R5G5B5, 2, 1, 4, CV_1555, 0, F_(B8G8R8A8_TYPELESS), F_(B8G8R8A8_UNORM), F_(B8G8R8A8_UNORM_SRGB) },
    { D3DFMT_X1R5G5B5, 2, 1, 4, CV_X555, 0, F_(B8G8R8X8_TYPELESS), F_(B8G8R8X8_UNORM), F_(B8G8R8X8_UNORM_SRGB) }, { D3DFMT_A4R4G4B4, 2, 1, 4, CV_4444, 0, F_(B8G8R8A8_TYPELESS), F_(B8G8R8A8_UNORM), F_(B8G8R8A8_UNORM_SRGB) },
    { D3DFMT_X4R4G4B4, 2, 1, 4, CV_X444, 0, F_(B8G8R8X8_TYPELESS), F_(B8G8R8X8_UNORM), F_(B8G8R8X8_UNORM_SRGB) }, { D3DFMT_A2R10G10B10, 4, 1, 4, CV_A2RGB, 0, F_(R10G10B10A2_UNORM), F_(R10G10B10A2_UNORM) }, { D3DFMT_A2B10G10R10, 4, 1, 4, 0, 0, F_(R10G10B10A2_UNORM), F_(R10G10B10A2_UNORM) },
    { D3DFMT_G16R16, 4, 1, 4, 0, 3, F_(R16G16_UNORM), F_(R16G16_UNORM) }, { D3DFMT_A16B16G16R16, 8, 1, 8, 0, 0, F_(R16G16B16A16_UNORM), F_(R16G16B16A16_UNORM) }, { D3DFMT_R16F, 2, 1, 2, 0, 2, F_(R16_FLOAT), F_(R16_FLOAT) }, { D3DFMT_G16R16F, 4, 1, 4, 0, 3, F_(R16G16_FLOAT), F_(R16G16_FLOAT) },
    { D3DFMT_A16B16G16R16F, 8, 1, 8, 0, 0, F_(R16G16B16A16_FLOAT), F_(R16G16B16A16_FLOAT) }, { D3DFMT_R32F, 4, 1, 4, 0, 2, F_(R32_FLOAT), F_(R32_FLOAT) }, { D3DFMT_G32R32F, 8, 1, 8, 0, 3, F_(R32G32_FLOAT), F_(R32G32_FLOAT) }, { D3DFMT_A32B32G32R32F, 16, 1, 16, 0, 0, F_(R32G32B32A32_FLOAT), F_(R32G32B32A32_FLOAT) },
    { D3DFMT_L8, 1, 1, 1, 0, 1, F_(R8_UNORM), F_(R8_UNORM) }, { D3DFMT_A8L8, 2, 1, 4, CV_AL8, 0, F_(B8G8R8A8_TYPELESS), F_(B8G8R8A8_UNORM), F_(B8G8R8A8_UNORM_SRGB) }, { D3DFMT_A4L4, 1, 1, 4, CV_AL4, 0, F_(B8G8R8A8_TYPELESS), F_(B8G8R8A8_UNORM), F_(B8G8R8A8_UNORM_SRGB) },
    { D3DFMT_A8, 1, 1, 1, 0, 0, F_(A8_UNORM), F_(A8_UNORM) }, { D3DFMT_L16, 2, 1, 2, 0, 1, F_(R16_UNORM), F_(R16_UNORM) }, { D3DFMT_V8U8, 2, 1, 2, 0, 3, F_(R8G8_SNORM), F_(R8G8_SNORM) }, { D3DFMT_Q8W8V8U8, 4, 1, 4, 0, 0, F_(R8G8B8A8_SNORM), F_(R8G8B8A8_SNORM) },
    { D3DFMT_V16U16, 4, 1, 4, 0, 3, F_(R16G16_SNORM), F_(R16G16_SNORM) }, { D3DFMT_L6V5U5, 2, 1, 8, CV_LUV5, 0, F_(R16G16B16A16_SNORM), F_(R16G16B16A16_SNORM) }, { D3DFMT_X8L8V8U8, 4, 1, 8, CV_LUV8, 0, F_(R16G16B16A16_SNORM), F_(R16G16B16A16_SNORM) },
    { D3DFMT_DXT1, 8, 4, 8, 0, 0, F_(BC1_TYPELESS), F_(BC1_UNORM), F_(BC1_UNORM_SRGB) }, { D3DFMT_DXT2, 16, 4, 16, 0, 0, F_(BC2_TYPELESS), F_(BC2_UNORM), F_(BC2_UNORM_SRGB) }, { D3DFMT_DXT3, 16, 4, 16, 0, 0, F_(BC2_TYPELESS), F_(BC2_UNORM), F_(BC2_UNORM_SRGB) },
    { D3DFMT_DXT4, 16, 4, 16, 0, 0, F_(BC3_TYPELESS), F_(BC3_UNORM), F_(BC3_UNORM_SRGB) }, { D3DFMT_DXT5, 16, 4, 16, 0, 0, F_(BC3_TYPELESS), F_(BC3_UNORM), F_(BC3_UNORM_SRGB) }, { MAKEFOURCC('A', 'T', 'I', '1'), 8, 4, 8, 0, 1, F_(BC4_UNORM), F_(BC4_UNORM) },
    { MAKEFOURCC('A', 'T', 'I', '2'), 16, 4, 16, CV_ATI2, 3, F_(BC5_UNORM), F_(BC5_UNORM) },
    { D3DFMT_D24S8, 4, 1, 4, 0, 1, F_(R24G8_TYPELESS), F_(R24_UNORM_X8_TYPELESS), F_(UNKNOWN), F_(D24_UNORM_S8_UINT) }, { D3DFMT_D24X8, 4, 1, 4, 0, 1, F_(R24G8_TYPELESS), F_(R24_UNORM_X8_TYPELESS), F_(UNKNOWN), F_(D24_UNORM_S8_UINT) },
    { D3DFMT_D24X4S4, 4, 1, 4, 0, 1, F_(R24G8_TYPELESS), F_(R24_UNORM_X8_TYPELESS), F_(UNKNOWN), F_(D24_UNORM_S8_UINT) }, { D3DFMT_D24FS8, 4, 1, 4, 0, 1, F_(R24G8_TYPELESS), F_(R24_UNORM_X8_TYPELESS), F_(UNKNOWN), F_(D24_UNORM_S8_UINT) }, { D3DFMT_D15S1, 2, 1, 4, 0, 1, F_(R24G8_TYPELESS), F_(R24_UNORM_X8_TYPELESS), F_(UNKNOWN), F_(D24_UNORM_S8_UINT) },
    { MAKEFOURCC('I', 'N', 'T', 'Z'), 4, 1, 4, 0, 1, F_(R24G8_TYPELESS), F_(R24_UNORM_X8_TYPELESS), F_(UNKNOWN), F_(D24_UNORM_S8_UINT) }, { D3DFMT_D16, 2, 1, 2, 0, 1, F_(R16_TYPELESS), F_(R16_UNORM), F_(UNKNOWN), F_(D16_UNORM) }, { D3DFMT_D16_LOCKABLE, 2, 1, 2, 0, 1, F_(R16_TYPELESS), F_(R16_UNORM), F_(UNKNOWN), F_(D16_UNORM) },
    { D3DFMT_D32, 4, 1, 4, 0, 1, F_(R32_TYPELESS), F_(R32_FLOAT), F_(UNKNOWN), F_(D32_FLOAT) }, { D3DFMT_D32F_LOCKABLE, 4, 1, 4, 0, 1, F_(R32_TYPELESS), F_(R32_FLOAT), F_(UNKNOWN), F_(D32_FLOAT) },
};
static const Fmt *format_of(DWORD f) { for (const Fmt &x : formats) if (x.f == f) return &x; return NULL; }
/* One line from the way Direct3D 9 stores it to the way of the texture */
static void line_in(int cv, const uint8_t *s, uint8_t *d, unsigned n)      /* n: dots or blocks */
{
    const uint16_t *w = (const uint16_t *)s; const uint32_t *l = (const uint32_t *)s; uint32_t *o = (uint32_t *)d; int16_t *q = (int16_t *)d;
    switch (cv) {
    case CV_565: for (unsigned i = 0; i < n; i++) { uint32_t v = w[i], r = v >> 11, g = v >> 5 & 63, b = v & 31; o[i] = 0xff000000 | (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2); } break;
    case CV_1555: case CV_X555: for (unsigned i = 0; i < n; i++) { uint32_t v = w[i], r = v >> 10 & 31, g = v >> 5 & 31, b = v & 31; o[i] = (cv == CV_X555 || v >> 15 ? 0xff000000 : 0) | (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2); } break;
    case CV_4444: case CV_X444: for (unsigned i = 0; i < n; i++) { uint32_t v = w[i]; o[i] = (cv == CV_X444 ? 0xff000000 : (v >> 12) * 0x11000000u) | (v >> 8 & 15) * 0x110000 | (v >> 4 & 15) * 0x1100 | (v & 15) * 0x11; } break;
    case CV_AL8: for (unsigned i = 0; i < n; i++) { uint32_t v = w[i]; o[i] = (v >> 8) << 24 | (v & 255) * 0x10101; } break;
    case CV_AL4: for (unsigned i = 0; i < n; i++) { uint32_t v = s[i]; o[i] = (v >> 4) * 0x11000000u | (v & 15) * 0x111111; } break;
    case CV_XBGR: for (unsigned i = 0; i < n; i++) o[i] = l[i] | 0xff000000; break;
    case CV_A2RGB: for (unsigned i = 0; i < n; i++) { uint32_t v = l[i]; o[i] = (v & 0xc00ffc00) | (v >> 20 & 1023) | (v & 1023) << 20; } break;
    case CV_LUV5: for (unsigned i = 0; i < n; i++, q += 4) { int v = w[i], u = v & 31, t = v >> 5 & 31; if (u > 15) u -= 32; if (t > 15) t -= 32; q[0] = u * 32767 / (u < 0 ? 16 : 15); q[1] = t * 32767 / (t < 0 ? 16 : 15); q[2] = (v >> 10) * 32767 / 63; q[3] = 32767; } break;
    case CV_LUV8: for (unsigned i = 0; i < n; i++, q += 4) { uint32_t v = l[i]; int u = (int8_t)v, t = (int8_t)(v >> 8); q[0] = (u < -127 ? -127 : u) * 32767 / 127; q[1] = (t < -127 ? -127 : t) * 32767 / 127; q[2] = (v >> 16 & 255) * 32767 / 255; q[3] = 32767; } break;
    case CV_ATI2: for (unsigned i = 0; i < n; i++) { memcpy(d + i * 16, s + i * 16 + 8, 8); memcpy(d + i * 16 + 8, s + i * 16, 8); } break;
    }
}
static void line_out(int cv, const uint8_t *s, uint8_t *d, unsigned n)
{
    const uint32_t *l = (const uint32_t *)s; uint16_t *w = (uint16_t *)d; uint32_t *o = (uint32_t *)d;
    switch (cv) {
    case CV_565: for (unsigned i = 0; i < n; i++) { uint32_t v = l[i]; w[i] = (v >> 19 & 31) << 11 | (v >> 10 & 63) << 5 | (v >> 3 & 31); } break;
    case CV_1555: case CV_X555: for (unsigned i = 0; i < n; i++) { uint32_t v = l[i]; w[i] = (v >> 31) << 15 | (v >> 19 & 31) << 10 | (v >> 11 & 31) << 5 | (v >> 3 & 31); } break;
    case CV_4444: case CV_X444: for (unsigned i = 0; i < n; i++) { uint32_t v = l[i]; w[i] = (v >> 28) << 12 | (v >> 20 & 15) << 8 | (v >> 12 & 15) << 4 | (v >> 4 & 15); } break;
    case CV_AL8: for (unsigned i = 0; i < n; i++) w[i] = l[i] >> 24 << 8 | (l[i] & 255); break;
    case CV_XBGR: memcpy(d, s, n * 4); break;
    case CV_A2RGB: for (unsigned i = 0; i < n; i++) { uint32_t v = l[i]; o[i] = (v & 0xc00ffc00) | (v >> 20 & 1023) | (v & 1023) << 20; } break;
    default: memset(d, 0, n);
    }
}

/* ---------- Things that a device has ---------- */
static X3DCounts counts;     /* for the log */
struct Thing { int type; virtual ~Thing() {} explicit Thing(int t) : type(t) {} };
enum { T_TEX = 1, T_BUF, T_DECL, T_PROG, T_QUERY };
struct Tex : Thing {
    unsigned kind = 0, w = 0, h = 0, d = 0, levels = 0, faces = 1, samples = 1; DWORD usage = 0; const Fmt *f = NULL; bool autogen = false, old_mips = false, shadow = false; unsigned lod = 0;
    ID3D11Resource *res = NULL, *flat = NULL; ID3D11ShaderResourceView *srv[2] = {}; bool flat_old = true;      /* flat: the same with one sample for each dot */
    std::vector<ID3D11RenderTargetView *> rtv; std::vector<ID3D11DepthStencilView *> dsv; int64_t bytes = 0;
    Tex() : Thing(T_TEX) {}
    ~Tex() override { if (res) { counts.textures--; counts.texture_bytes -= bytes; } for (auto &v : rtv) drop(v); for (auto &v : dsv) drop(v); drop(srv[0]); drop(srv[1]); drop(flat); drop(res); }
    unsigned sub(unsigned part) const { return (part & 15) + (part >> 4) * levels; }
    unsigned lw(unsigned part) const { unsigned v = w >> (part & 15); return v ? v : 1; }
    unsigned lh(unsigned part) const { unsigned v = h >> (part & 15); return v ? v : 1; }
    unsigned ld(unsigned part) const { unsigned v = kind == 2 ? d >> (part & 15) : 1; return v ? v : 1; }
    int64_t size_of() const; void count() { bytes = size_of(); counts.textures++; counts.texture_bytes += bytes; }
    bool make(); ID3D11ShaderResourceView *view(bool srgb); ID3D11RenderTargetView *target(unsigned part, bool srgb); ID3D11DepthStencilView *depth(unsigned part, bool only_read = false); void use_for_reading();
};
/* Each buffer takes 64 KB on the Xbox, no matter how small it is, and a game makes thousands of them with 15 KB on average: some hundred MB for nothing.  So those
   that the game does not write all the time share big ones, one kind for vertices and one for indices. */
#define SHARE_SIZE (1u << 20)
#define SHARE_MOST (SHARE_SIZE / 4)
#define SHARE_STEP 256u
struct Share { ID3D11Buffer *b = NULL; bool index = false; unsigned used = 0, most = SHARE_SIZE, top = 0; std::map<unsigned, unsigned> free; };       /* free: place > size; most: no free part is bigger; top: from here on it is as new */
static std::vector<Share *> shares;
struct Buf : Thing {
    ID3D11Buffer *b = NULL; unsigned size = 0, isize = 0, at = 0; Share *in = NULL; bool dynamic = false, fresh = true, old = false; std::vector<uint8_t> copy;       /* copy: of indices, for fans; at: its place in b; old: there is still something else */
    Buf() : Thing(T_BUF) {} ~Buf() override { if (b) { counts.buffers--; counts.buffer_bytes -= size; } if (in) leave(); else { if (b) counts.buffers_real--; drop(b); } }
    bool share(); void leave(); void clear(); unsigned part() const { return (size + SHARE_STEP - 1) & ~(SHARE_STEP - 1); }
};
struct Decl : Thing { std::vector<D3DVERTEXELEMENT9> e; bool flat = false; uint32_t serial = 0; Decl() : Thing(T_DECL) {} };       /* flat: the positions are places on the screen already */
struct Program : Thing { bool pixel = false; std::vector<DWORD> code; uint32_t serial = 0; unsigned version() const { return code[0] & 0xffff; } Program() : Thing(T_PROG) {} };
struct Question : Thing { D3DQUERYTYPE t = D3DQUERYTYPE_EVENT; ID3D11Query *q = NULL; bool begun = false; Question() : Thing(T_QUERY) {} ~Question() override { drop(q); } };
static uint32_t serials = 1;
/* The same vertex layout or program has the same number, no matter how many times a game makes it: Oblivion makes a layout for each object of the world, and each of
   them had its own program for the graphics card, thousands of the same kind. */
static uint32_t serial_of(char kind, const void *p, size_t n)
{
    static std::unordered_map<std::string, uint32_t> known; std::string k(1, kind); k.append((const char *)p, n); uint32_t &v = known[k]; if (!v) v = serials++; return v;
}
/* Memory for something new.  Small things are added up. */
static bool room(int64_t bytes)
{
    static int64_t sum; sum += bytes; if (sum < 1 << 20 || !x3dh_room) return true; uint32_t mb = (uint32_t)((sum + 0xfffff) >> 20); sum = 0; return x3dh_room(mb);
}
/* A part of a big buffer.  The graphics card does its work in the order of the calls, so a part can be used again at once. */
bool Buf::share()
{
    unsigned n = part(); if (dynamic || !n || n > SHARE_MOST) return false; Share *s = NULL; std::map<unsigned, unsigned>::iterator f;
    for (Share *x : shares) {
        if (x->index != (isize != 0) || x->most < n) continue; unsigned most = 0; for (f = x->free.begin(); f != x->free.end() && f->second < n; ++f) if (f->second > most) most = f->second;
        if (f != x->free.end()) { s = x; break; } x->most = most;
    }
    if (!s) {
        D3D11_BUFFER_DESC d = { SHARE_SIZE, D3D11_USAGE_DEFAULT, isize ? (UINT)D3D11_BIND_INDEX_BUFFER : (UINT)D3D11_BIND_VERTEX_BUFFER }; ID3D11Buffer *big = NULL; if (!room(SHARE_SIZE) || FAILED(dev->CreateBuffer(&d, NULL, &big))) return false;
        s = new Share; s->b = big; s->index = isize != 0; s->free[0] = SHARE_SIZE; shares.push_back(s); counts.buffers_real++; f = s->free.begin();
    }
    at = f->first; unsigned left = f->second - n; s->free.erase(f); if (left) s->free[at + n] = left; s->used += n; in = s; b = s->b; old = at < s->top; if (at + n > s->top) s->top = at + n; return true;
}
static void share_drop(Share *s) { for (size_t i = 0; i < shares.size(); i++) if (shares[i] == s) { shares[i] = shares.back(); shares.pop_back(); break; } drop(s->b); delete s; counts.buffers_real--; }
void Buf::leave()
{
    Share *s = in; unsigned n = part(), a = at; auto next = s->free.lower_bound(a); s->used -= n;
    if (next != s->free.end() && a + n == next->first) { n += next->second; next = s->free.erase(next); } if (next != s->free.begin()) { auto prev = std::prev(next); if (prev->first + prev->second == a) { a = prev->first; n += prev->second; s->free.erase(prev); } }
    s->free[a] = n; if (n > s->most) s->most = n; in = NULL; b = NULL; if (s->used) return; for (Share *x : shares) if (x != s && x->index == s->index && !x->used) { share_drop(s); return; }       /* one empty one stays */
}
void Buf::clear() { static uint8_t none[SHARE_MOST]; D3D11_BOX x = { at, 0, 0, at + size, 1, 1 }; ctx->UpdateSubresource(b, 0, &x, none, size, size); old = false; }
int64_t Tex::size_of() const
{
    int64_t n = 0; for (unsigned l = 0; l < levels; l++) { unsigned x = lw(l), y = lh(l); if (f->block == 4) { x = (x + 3) / 4; y = (y + 3) / 4; } n += (int64_t)x * y * ld(l) * faces * samples * (f->out ? f->out : 4); } return n;
}

bool Tex::make()
{
    if (!room(size_of())) { static unsigned n; if (!(n & n++)) say("no memory for a texture of %ux%u, number %u", w, h, n); return false; }
    HRESULT hr; UINT bind = 0, misc = 0; if (f->depth) bind = D3D11_BIND_DEPTH_STENCIL | (samples == 1 ? D3D11_BIND_SHADER_RESOURCE : 0);
    else { bind = D3D11_BIND_SHADER_RESOURCE; UINT s = 0; dev->CheckFormatSupport(f->view, &s); if ((s & D3D11_FORMAT_SUPPORT_RENDER_TARGET) && kind != 2 && ((usage & D3DUSAGE_RENDERTARGET) || autogen || kind == 3)) bind |= D3D11_BIND_RENDER_TARGET; if (autogen && (bind & D3D11_BIND_RENDER_TARGET)) misc |= D3D11_RESOURCE_MISC_GENERATE_MIPS; else autogen = false; }
    if (kind == 2) { D3D11_TEXTURE3D_DESC t = { w, h, d, levels, f->res, D3D11_USAGE_DEFAULT, bind, 0, misc }; hr = dev->CreateTexture3D(&t, NULL, (ID3D11Texture3D **)&res); }
    else {
        UINT W_ = w, H_ = h; if (f->block == 4) { W_ = (w + 3) & ~3; H_ = (h + 3) & ~3; }       /* here the size must be a multiple of the blocks */
        D3D11_TEXTURE2D_DESC t = { W_, H_, levels, faces, f->res, { samples, 0 }, D3D11_USAGE_DEFAULT, bind, 0, misc }; if (kind == 1) t.MiscFlags |= D3D11_RESOURCE_MISC_TEXTURECUBE; hr = dev->CreateTexture2D(&t, NULL, (ID3D11Texture2D **)&res);
        if (FAILED(hr) && samples > 1) { t.SampleDesc.Count = samples = 1; if (f->depth) t.BindFlags |= D3D11_BIND_SHADER_RESOURCE; hr = dev->CreateTexture2D(&t, NULL, (ID3D11Texture2D **)&res); }
    }
    if (FAILED(hr)) { static unsigned n; if (!(n & n++)) say("no texture: kind %u, %ux%ux%u, %u levels, format %lu, usage %lx: 0x%lx, number %u", kind, w, h, d, levels, f->f, usage, (unsigned long)hr, n); return false; }
    rtv.assign(faces * levels * 2, NULL); dsv.assign(faces * levels * 2, NULL); shadow = f->depth && f->f != MAKEFOURCC('I', 'N', 'T', 'Z') && (kind == 0); count(); return true;
}
ID3D11ShaderResourceView *Tex::view(bool srgb)
{
    int i = srgb && f->srgb != DXGI_FORMAT_UNKNOWN; if (srv[i] || !res) return srv[i];
    D3D11_SHADER_RESOURCE_VIEW_DESC v; memset(&v, 0, sizeof v); v.Format = i ? f->srgb : f->view; ID3D11Resource *r = samples > 1 ? flat : res; if (!r) return NULL;
    if (kind == 2) { v.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE3D; v.Texture3D.MipLevels = levels; } else if (kind == 1) { v.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE; v.TextureCube.MipLevels = levels; } else { v.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; v.Texture2D.MipLevels = levels; }
    HRESULT hr = dev->CreateShaderResourceView(r, &v, &srv[i]); if (FAILED(hr)) ONCE("no view of format %lu: 0x%lx", f->f, (unsigned long)hr); return srv[i];
}
ID3D11RenderTargetView *Tex::target(unsigned part, bool srgb)
{
    if (!res || f->depth) return NULL; if (f->srgb == DXGI_FORMAT_UNKNOWN || f->bytes < 4) srgb = false; ID3D11RenderTargetView *&t = rtv[sub(part) * 2 + srgb]; if (t) return t;
    D3D11_RENDER_TARGET_VIEW_DESC v; memset(&v, 0, sizeof v); v.Format = srgb ? f->srgb : f->view;
    if (samples > 1) v.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DMS; else if (faces == 1) { v.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D; v.Texture2D.MipSlice = part & 15; } else { v.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY; v.Texture2DArray.MipSlice = part & 15; v.Texture2DArray.FirstArraySlice = part >> 4; v.Texture2DArray.ArraySize = 1; }
    HRESULT hr = dev->CreateRenderTargetView(res, &v, &t); if (FAILED(hr)) ONCE("cannot draw into format %lu: 0x%lx", f->f, (unsigned long)hr); return t;
}
ID3D11DepthStencilView *Tex::depth(unsigned part, bool only_read)
{
    if (!res || !f->depth) return NULL; ID3D11DepthStencilView *&t = dsv[sub(part) * 2 + only_read]; if (t) return t; D3D11_DEPTH_STENCIL_VIEW_DESC v; memset(&v, 0, sizeof v); v.Format = f->depth; if (only_read) v.Flags = D3D11_DSV_READ_ONLY_DEPTH | (f->depth == F_(D24_UNORM_S8_UINT) ? D3D11_DSV_READ_ONLY_STENCIL : 0);
    if (samples > 1) v.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DMS; else if (faces == 1) { v.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D; v.Texture2D.MipSlice = part & 15; } else { v.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY; v.Texture2DArray.MipSlice = part & 15; v.Texture2DArray.FirstArraySlice = part >> 4; v.Texture2DArray.ArraySize = 1; }
    HRESULT hr = dev->CreateDepthStencilView(res, &v, &t); if (FAILED(hr)) ONCE("no depth view of format %lu: 0x%lx", f->f, (unsigned long)hr); return t;
}
/* Before something reads it: one sample for each dot, and the smaller levels */
void Tex::use_for_reading()
{
    if (samples > 1 && res) {
        if (!flat) { D3D11_TEXTURE2D_DESC t; ((ID3D11Texture2D *)res)->GetDesc(&t); t.SampleDesc.Count = 1; t.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; dev->CreateTexture2D(&t, NULL, (ID3D11Texture2D **)&flat); flat_old = true; }
        if (flat_old && flat) { ctx->ResolveSubresource(flat, 0, res, 0, f->view); flat_old = false; }
    }
    if (old_mips && autogen) { ID3D11ShaderResourceView *v = view(false); if (v) ctx->GenerateMips(v); old_mips = false; }
}

/* ---------- Programs of the graphics card ---------- */
using ShaderConv::VSOutputDecls; using ShaderConv::VSInputDecls; using ShaderConv::VSInputDecl; using ShaderConv::RasterStates;
struct VVar { ID3D11VertexShader *vs = NULL; ID3D11InputLayout *il = NULL; VSOutputDecls out; uint32_t out_id = 0; unsigned nf = 0, ni = 0, nb = 0; ShaderConv::ShaderConsts own[3]; bool ok = false; };
struct PVar { ID3D11PixelShader *ps = NULL; unsigned nf = 0, ni = 0, nb = 0; ShaderConv::ShaderConsts own[3]; bool ok = false; };
struct GVar { ID3D11GeometryShader *gs = NULL; VSOutputDecls out; uint32_t out_id = 0; bool ok = false; };
struct Bytes { std::string s; void add(const void *p, size_t n) { s.append((const char *)p, n); } template<class T> void add(const T &v) { add(&v, sizeof v); } };
static unsigned programs_made, programs_ms; static LARGE_INTEGER qpf;
static double now_ms() { LARGE_INTEGER c; QueryPerformanceCounter(&c); return c.QuadPart * 1000.0 / qpf.QuadPart; }

static const char *link_name(unsigned u)
{
    switch (u) {
    case D3DDECLUSAGE_VPOS: case D3DDECLUSAGE_POSITION: return "SV_POSITION"; case D3DDECLUSAGE_TEXCOORD: return "TEXCOORD"; case D3DDECLUSAGE_COLOR: return "COLOR"; case D3DDECLUSAGE_NORMAL: return "NORMAL"; case D3DDECLUSAGE_TANGENT: return "TANGENT";
    case D3DDECLUSAGE_BLENDWEIGHT: return "BLENDWEIGHT"; case D3DDECLUSAGE_BLENDINDICES: return "BLENDINDICES"; case D3DDECLUSAGE_PSIZE: return "PSIZE"; case D3DDECLUSAGE_BINORMAL: return "BINORMAL"; case D3DDECLUSAGE_TESSFACTOR: return "TESSFACTOR"; case D3DDECLUSAGE_FOG: return "FOG";
    case D3DDECLUSAGE_DEPTH: return "DEPTH"; case D3DDECLUSAGE_SAMPLE: return "SAMPLE"; case D3DDECLUSAGE_CLIPDISTANCE: return "SV_ClipDistance"; case D3DDECLUSAGE_POINTSPRITE: return "POINTSPRITE"; case D3DDECLUSAGE_VFACE: return "SV_IsFrontFace"; case D3DDECLUSAGE_POSITIONT: return "POSITIONT";
    }
    return "NONE";
}
static std::vector<Sig> link_sig(const VSOutputDecls &o, bool in)
{
    std::vector<Sig> l;
    for (unsigned i = 0; i < o.GetSize(); i++) {
        const auto &e = o[i]; if (!e.WriteMask && in) continue; unsigned v = e.Usage == D3DDECLUSAGE_POSITION || e.Usage == D3DDECLUSAGE_VPOS ? 1 : e.Usage == D3DDECLUSAGE_CLIPDISTANCE ? 2 : e.Usage == D3DDECLUSAGE_VFACE ? 9 : 0;
        Sig s = { link_name(e.Usage), e.UsageIndex, v, e.Usage == D3DDECLUSAGE_VFACE ? 1u : 3u, e.RegIndex, (uint8_t)e.WriteMask, (uint8_t)(in ? e.WriteMask : 15 & ~e.WriteMask) }; size_t k = l.size(); l.push_back(s);
        for (; k && l[k - 1].reg > l[k].reg; k--) std::swap(l[k - 1], l[k]);
    }
    return l;
}
static uint32_t link_id(const VSOutputDecls &o)
{
    static std::unordered_map<std::string, uint32_t> ids; Bytes b; for (unsigned i = 0; i < o.GetSize(); i++) b.add((uint32_t)(o[i].Usage | o[i].UsageIndex << 5 | o[i].RegIndex << 9 | o[i].WriteMask << 13)); uint64_t c = o.CentroidMask; b.add(c); auto &v = ids[b.s]; if (!v) v = ids.size(); return v;
}
static DXGI_FORMAT vertex_format(BYTE t, unsigned *type, unsigned *conv_)
{
    static const DXGI_FORMAT f[] = { F_(R32_FLOAT), F_(R32G32_FLOAT), F_(R32G32B32_FLOAT), F_(R32G32B32A32_FLOAT), F_(B8G8R8A8_UNORM), F_(R8G8B8A8_UINT), F_(R16G16_SINT), F_(R16G16B16A16_SINT), F_(R8G8B8A8_UNORM), F_(R16G16_SNORM), F_(R16G16B16A16_SNORM), F_(R16G16_UNORM), F_(R16G16B16A16_UNORM), F_(R10G10B10A2_UINT), F_(R10G10B10A2_UINT), F_(R16G16_FLOAT), F_(R16G16B16A16_FLOAT) };
    *type = t == D3DDECLTYPE_UBYTE4 || t == D3DDECLTYPE_UDEC3 || t == D3DDECLTYPE_DEC3N ? 1 : t == D3DDECLTYPE_SHORT2 || t == D3DDECLTYPE_SHORT4 ? 2 : 3;
    *conv_ = t == D3DDECLTYPE_UDEC3 ? VSInputDecl::UDEC3 : t == D3DDECLTYPE_DEC3N ? VSInputDecl::DEC3N : t == D3DDECLTYPE_UBYTE4 || t == D3DDECLTYPE_SHORT2 || t == D3DDECLTYPE_SHORT4 ? VSInputDecl::NeedsIntToFloatConversion : VSInputDecl::None;
    return t < 17 ? f[t] : F_(UNKNOWN);
}
#define MAX_IN 16
static VSInputDecls inputs_of(const std::vector<D3DVERTEXELEMENT9> &e)
{
    VSInputDecls l(MAXD3DDECLLENGTH);
    for (unsigned i = 0; i < e.size() && i < MAX_IN; i++) { unsigned t, c; vertex_format(e[i].Type, &t, &c); bool flat = e[i].Usage == D3DDECLUSAGE_POSITIONT && !e[i].UsageIndex; l.AddDecl(flat ? D3DDECLUSAGE_POSITION : e[i].Usage, e[i].UsageIndex, i, flat, c); }
    return l;
}
/* code NULL: the positions are on the screen already */
static VVar *make_vs(const std::vector<DWORD> *code, const std::vector<D3DVERTEXELEMENT9> &e, const RasterStates &rs, const UINT *freq)
{
    VVar *v = new VVar; VSInputDecls in = inputs_of(e); void *made = NULL; size_t size = 0; HRESULT hr; double t = now_ms();
    if (code) {
        ShaderConv::ConvertShaderArgs a(9, 0, rs); a.type = ShaderConv::ConvertShaderArgs::SHADER_TYPE::SHADER_TYPE_VERTEX; a.pVsOutputDecl = &v->out; a.pVsInputDecl = &in; a.pPsInputDecl = NULL; a.legacyByteCode.m_pByteCode = (void *)code->data(); a.legacyByteCode.m_byteCodeSize = code->size() * 4;
        hr = conv.ConvertShader(a); made = a.convertedByteCode.m_pByteCode; size = a.convertedByteCode.m_byteCodeSize; v->nf = a.maxFloatConstsUsed; v->ni = a.maxIntConstsUsed; v->nb = a.maxBoolConstsUsed; for (int i = 0; i < 3; i++) v->own[i] = a.m_inlineConsts[i];
    } else { ShaderConv::ConvertTLShaderArgs a(9, 0, in, v->out); hr = conv.ConvertTLShader(a); made = a.convertedByteCode.m_pByteCode; size = a.convertedByteCode.m_byteCodeSize; }
    if (FAILED(hr) || !made) { ONCE("a vertex program could not be converted: 0x%lx", (unsigned long)hr); return v; }
    std::vector<Sig> sig; std::vector<D3D11_INPUT_ELEMENT_DESC> il; uint32_t regs = 0;
    for (unsigned i = 0; i < e.size() && i < MAX_IN; i++) {
        unsigned usage = e[i].Usage == D3DDECLUSAGE_POSITIONT ? (unsigned)D3DDECLUSAGE_POSITION : e[i].Usage, reg = in.FindRegisterIndex(usage, e[i].UsageIndex), type, c; if (reg == (unsigned)VSInputDecls::INVALID_INDEX || reg >= 32 || regs >> reg & 1) continue; regs |= 1u << reg;       /* the numbers are those of the program now */
        DXGI_FORMAT f = vertex_format(e[i].Type, &type, &c); if (f == F_(UNKNOWN)) continue; const char *name = usage == D3DDECLUSAGE_POSITION ? "POSITION" : link_name(usage); Sig s = { name, e[i].UsageIndex, 0, type, reg, 15, 15 }; sig.push_back(s); UINT q = freq[e[i].Stream];
        D3D11_INPUT_ELEMENT_DESC d = { name, e[i].UsageIndex, f, e[i].Stream, e[i].Offset, q & D3DSTREAMSOURCE_INSTANCEDATA ? D3D11_INPUT_PER_INSTANCE_DATA : D3D11_INPUT_PER_VERTEX_DATA, q & D3DSTREAMSOURCE_INSTANCEDATA ? q & 0x3fffffff : 0 }; il.push_back(d);
    }
    for (size_t i = 1; i < sig.size(); i++) for (size_t k = i; k && sig[k - 1].reg > sig[k].reg; k--) std::swap(sig[k - 1], sig[k]);       /* in the order of the registers, else the graphics card refuses it */
    std::vector<uint8_t> c = container(sig, link_sig(v->out, false), made, size); ShaderConv::ByteCode bc; bc.m_pByteCode = made; ShaderConv::ShaderConverterAPI::CleanUpConvertedShader(bc);
    hr = dev->CreateVertexShader(c.data(), c.size(), NULL, &v->vs); if (FAILED(hr)) { ONCE("no vertex program: 0x%lx", (unsigned long)hr); return v; }
    if (!il.empty()) { hr = dev->CreateInputLayout(il.data(), il.size(), c.data(), c.size(), &v->il); if (FAILED(hr)) { ONCE("no vertex layout: 0x%lx", (unsigned long)hr); return v; } }
    v->out_id = link_id(v->out); v->ok = true; programs_made++; programs_ms += (unsigned)((now_ms() - t) * 1000); return v;
}
bool x9_fixed;       /* for the converter: this is a program for the fixed functions */
static PVar *make_ps(const std::vector<DWORD> &code, const RasterStates &rs, const VSOutputDecls &from, bool fixed = false)
{
    x9_fixed = fixed;
    PVar *v = new PVar; double t = now_ms(); VSOutputDecls o; unsigned n = from.GetSize(); RasterStates r = rs; for (unsigned i = 0; i < n; i++) if (!(from[i].Usage == D3DDECLUSAGE_CLIPDISTANCE && i + 1 == n)) o.AddDecl(from[i]); r.UserClipPlanes = 0;
    VSInputDecls none(ShaderConv::MAX_VS_INPUT_REGS); ShaderConv::ConvertShaderArgs a(9, 0, r); a.type = ShaderConv::ConvertShaderArgs::SHADER_TYPE::SHADER_TYPE_PIXEL; a.pVsInputDecl = &none; a.pPsInputDecl = &o; a.pVsOutputDecl = NULL; a.legacyByteCode.m_pByteCode = (void *)code.data(); a.legacyByteCode.m_byteCodeSize = code.size() * 4; a.outputRegistersMask = 0;
    HRESULT hr = conv.ConvertShader(a); if (FAILED(hr) || !a.convertedByteCode.m_pByteCode) { ONCE("a pixel program (%lx) could not be converted: 0x%lx", code[0], (unsigned long)hr); return v; }
    v->nf = a.maxFloatConstsUsed; v->ni = a.maxIntConstsUsed; v->nb = a.maxBoolConstsUsed; for (int i = 0; i < 3; i++) v->own[i] = a.m_inlineConsts[i];
    for (auto &x : a.AddedSystemSemantics) o.AddDecl(x);
    std::vector<Sig> out; for (unsigned i = 0; i < 4; i++) if (a.outputRegistersMask >> i & 1) { Sig s = { "SV_Target", i, 0, 3, i, 15, 0 }; out.push_back(s); } if (a.outputRegistersMask & ShaderConv::DEPTH_OUTPUT_MASK) { Sig s = { "SV_Depth", 0, 0, 3, 0xffffffffu, 1, 14 }; out.push_back(s); }
    std::vector<uint8_t> c = container(link_sig(o, true), out, a.convertedByteCode.m_pByteCode, a.convertedByteCode.m_byteCodeSize); ShaderConv::ShaderConverterAPI::CleanUpConvertedShader(a.convertedByteCode);
    hr = dev->CreatePixelShader(c.data(), c.size(), NULL, &v->ps); if (FAILED(hr)) { ONCE("no pixel program (%lx): 0x%lx", code[0], (unsigned long)hr); return v; } v->ok = true; programs_made++; programs_ms += (unsigned)((now_ms() - t) * 1000); return v;
}
static GVar *make_gs(const RasterStates &rs, VSOutputDecls &from)
{
    GVar *v = new GVar; ShaderConv::CreateGeometryShaderArgs a(9, 0, from, &v->out, rs); HRESULT hr = conv.CreateGeometryShader(a); if (FAILED(hr) || !a.m_GSByteCode.m_pByteCode) { ONCE("no geometry program: 0x%lx", (unsigned long)hr); return v; }
    std::vector<uint8_t> c = container(link_sig(from, true), link_sig(v->out, false), a.m_GSByteCode.m_pByteCode, a.m_GSByteCode.m_byteCodeSize); ShaderConv::ShaderConverterAPI::CleanUpConvertedShader(a.m_GSByteCode);
    hr = dev->CreateGeometryShader(c.data(), c.size(), NULL, &v->gs); if (FAILED(hr)) { ONCE("no geometry program: 0x%lx", (unsigned long)hr); return v; } v->out_id = link_id(v->out); v->ok = true; return v;
}
static std::unordered_map<std::string, VVar *> all_vs; static std::unordered_map<std::string, PVar *> all_ps; static std::unordered_map<std::string, GVar *> all_gs;

/* ---------- States of the graphics card, each made once ---------- */
struct BlendKey { uint8_t on, src, dst, op, srca, dsta, opa, cover, mask[4]; }; struct DepthKey { uint8_t z, write, func, st, fail, zfail, pass, sfunc, mask, wmask, two, cfail, czfail, cpass, cfunc, pad; }; struct RastKey { float bias, slope; uint8_t fill, cull, clip, scissor, ms, aa, depth_bits, pad; };
struct SampKey { float bias; uint32_t border; uint8_t u, v, w, mag, min, mip, top, aniso, compare, pad[3]; };
template<class K> struct KeyLess { bool operator()(const K &a, const K &b) const { return memcmp(&a, &b, sizeof(K)) < 0; } };
static std::map<BlendKey, ID3D11BlendState *, KeyLess<BlendKey>> blends; static std::map<DepthKey, ID3D11DepthStencilState *, KeyLess<DepthKey>> depths; static std::map<RastKey, ID3D11RasterizerState *, KeyLess<RastKey>> rasts; static std::map<SampKey, ID3D11SamplerState *, KeyLess<SampKey>> samps;
static ID3D11BlendState *blend_state(const BlendKey &k)
{
    auto &s = blends[k]; if (s) return s; D3D11_BLEND_DESC d; memset(&d, 0, sizeof d); d.AlphaToCoverageEnable = k.cover; d.IndependentBlendEnable = k.mask[1] != k.mask[0] || k.mask[2] != k.mask[0] || k.mask[3] != k.mask[0];
    auto al = [](unsigned b) { return (D3D11_BLEND)(b == 3 ? 5 : b == 4 ? 6 : b == 9 ? 7 : b == 10 ? 8 : b == 11 ? 2 : b == 16 ? 18 : b == 17 ? 19 : b); };
    for (int i = 0; i < 8; i++) { auto &t = d.RenderTarget[i]; t.BlendEnable = k.on; t.SrcBlend = (D3D11_BLEND)k.src; t.DestBlend = (D3D11_BLEND)k.dst; t.BlendOp = (D3D11_BLEND_OP)k.op; t.SrcBlendAlpha = al(k.srca); t.DestBlendAlpha = al(k.dsta); t.BlendOpAlpha = (D3D11_BLEND_OP)k.opa; t.RenderTargetWriteMask = i < 4 ? k.mask[i] : 0; if (!d.IndependentBlendEnable) break; }
    HRESULT hr = dev->CreateBlendState(&d, &s); if (FAILED(hr)) ONCE("no blend state: 0x%lx", (unsigned long)hr); return s;
}
static ID3D11DepthStencilState *depth_state(const DepthKey &k)
{
    auto &s = depths[k]; if (s) return s; D3D11_DEPTH_STENCIL_DESC d; memset(&d, 0, sizeof d); d.DepthEnable = k.z; d.DepthWriteMask = k.write ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO; d.DepthFunc = (D3D11_COMPARISON_FUNC)k.func; d.StencilEnable = k.st; d.StencilReadMask = k.mask; d.StencilWriteMask = k.wmask;
    D3D11_DEPTH_STENCILOP_DESC a = { (D3D11_STENCIL_OP)k.fail, (D3D11_STENCIL_OP)k.zfail, (D3D11_STENCIL_OP)k.pass, (D3D11_COMPARISON_FUNC)k.sfunc }, b = { (D3D11_STENCIL_OP)k.cfail, (D3D11_STENCIL_OP)k.czfail, (D3D11_STENCIL_OP)k.cpass, (D3D11_COMPARISON_FUNC)k.cfunc }; d.FrontFace = a; d.BackFace = k.two ? b : a;
    HRESULT hr = dev->CreateDepthStencilState(&d, &s); if (FAILED(hr)) ONCE("no depth state: 0x%lx", (unsigned long)hr); return s;
}
static ID3D11RasterizerState *rast_state(const RastKey &k)
{
    auto &s = rasts[k]; if (s) return s; D3D11_RASTERIZER_DESC d; memset(&d, 0, sizeof d); d.FillMode = k.fill == D3DFILL_WIREFRAME ? D3D11_FILL_WIREFRAME : D3D11_FILL_SOLID; d.CullMode = k.cull == D3DCULL_CW ? D3D11_CULL_FRONT : k.cull == D3DCULL_CCW ? D3D11_CULL_BACK : D3D11_CULL_NONE;
    d.DepthBias = (INT)(k.bias * (k.depth_bits == 16 ? 65536.0f : k.depth_bits == 32 ? 8388608.0f : 16777216.0f)); d.SlopeScaledDepthBias = k.slope; d.DepthClipEnable = k.clip; d.ScissorEnable = k.scissor; d.MultisampleEnable = k.ms; d.AntialiasedLineEnable = k.aa && !k.ms;
    HRESULT hr = dev->CreateRasterizerState(&d, &s); if (FAILED(hr)) ONCE("no rasterizer state: 0x%lx", (unsigned long)hr); return s;
}
static ID3D11SamplerState *samp_state(const SampKey &k)
{
    auto &s = samps[k]; if (s) return s; D3D11_SAMPLER_DESC d; memset(&d, 0, sizeof d); bool an = k.min == D3DTEXF_ANISOTROPIC || k.mag == D3DTEXF_ANISOTROPIC, li = k.min >= D3DTEXF_LINEAR, la = k.mag >= D3DTEXF_LINEAR, lm = k.mip >= D3DTEXF_LINEAR; int f = an ? 0x55 : (li ? 0x10 : 0) | (la ? 4 : 0) | (lm ? 1 : 0); if (k.compare) f |= 0x80; d.Filter = (D3D11_FILTER)f;
    auto ad = [](unsigned a) { return (D3D11_TEXTURE_ADDRESS_MODE)(a < 1 || a > 5 ? 1 : a); }; d.AddressU = ad(k.u); d.AddressV = ad(k.v); d.AddressW = ad(k.w); d.MipLODBias = k.bias < -16 ? -16 : k.bias > 15.9f ? 15.9f : k.bias; d.MaxAnisotropy = k.aniso < 1 ? 1 : k.aniso > 16 ? 16 : k.aniso;
    d.ComparisonFunc = k.compare ? D3D11_COMPARISON_LESS_EQUAL : D3D11_COMPARISON_NEVER; for (int i = 0; i < 4; i++) d.BorderColor[i] = (k.border >> (i == 3 ? 24 : 16 - i * 8) & 255) / 255.0f; d.MinLOD = k.top; d.MaxLOD = k.mip == D3DTEXF_NONE ? k.top : D3D11_FLOAT32_MAX;
    HRESULT hr = dev->CreateSamplerState(&d, &s); if (FAILED(hr)) ONCE("no sampler state: 0x%lx", (unsigned long)hr); return s;
}
/* A buffer for constants; written anew for each use */
struct CBuf {
    ID3D11Buffer *b = NULL; unsigned size = 0;
    ID3D11Buffer *put(const void *p, unsigned n)
    {
        if (n > size || !b) { drop(b); size = (n + 255) & ~255; D3D11_BUFFER_DESC d = { size, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0 }; if (FAILED(dev->CreateBuffer(&d, NULL, &b))) return NULL; }
        D3D11_MAPPED_SUBRESOURCE m; if (SUCCEEDED(ctx->Map(b, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, p, n); ctx->Unmap(b, 0); } return b;
    }
};

/* ---------- A device of a program in Linux ---------- */
enum : uint32_t { D_RT = 1, D_VP = 2, D_SC = 4, D_BLEND = 8, D_DEPTH = 16, D_RAST = 32, D_VS = 64, D_PS = 128, D_VB = 256, D_IB = 512, D_VF = 1024, D_VI = 2048, D_VBO = 4096, D_PF = 8192, D_PI = 16384, D_PB = 32768, D_FIX = 1 << 16, D_VX = 1 << 17, D_PX = 1 << 18, D_PX2 = 1 << 19, D_ALL = 0xfffff };
struct LightAt { D3DLIGHT9 l; bool on = false; };
struct Coming { X3DPicture p; bool on; double due; };
struct Shown { ID3D11Texture2D *t[3] = {}; ID3D11RenderTargetView *v[3] = {}; uint32_t serial = 0; unsigned w = 0, hh = 0; int next = 0; };
struct Device9 {
    uint32_t id; std::vector<Thing *> things; uint32_t dirty = D_ALL, dirty_tex = 0xfffff, dirty_samp = 0xfffff;
    DWORD rs[256], ss[20][14], tss[8][33]; Tex *tex[20]; struct { Buf *b; UINT offset, stride, freq; } st[16]; Buf *ib; Decl *decl; Program *vs, *ps; float vsf[256][4]; int vsi[16][4]; BOOL vsb[16]; float psf[224][4]; int psi[16][4]; BOOL psb[16];
    D3DMATRIX tr[266]; std::map<uint32_t, LightAt> lights; D3DMATERIAL9 mat; D3DVIEWPORT9 vp; RECT sc; float clip[6][4]; Tex *rt[4]; uint32_t rt_part[4]; Tex *ds; uint32_t ds_part;
    /* what is in use now */
    VVar *vv = NULL; PVar *pv = NULL; GVar *gv = NULL; CBuf cvf, cvi, cvb, cvx, cpf, cpi, cpb, cpx, cpx2; std::string vkey, pkey; float fix[256][4]; bool flat = false; unsigned samplers_of_ps = 0; uint32_t kinds_of_ps = 0; UINT prim = D3DPT_TRIANGLELIST; Tex *used_ds = NULL; bool small_ds = false; std::map<uint64_t, Tex *> other_ds;
    struct Twin { Tex *of = NULL, *big = NULL; uint32_t part = 0; } tw[4]; bool twins = false; Tex *tw_ds = NULL; uint32_t tw_part = 0; std::map<std::string, Tex *> bigs;        /* larger targets, see targets() */
    void untwin(); void settle(Tex *t) { if (twins) for (auto &x : tw) if (x.of == t) { untwin(); return; } }
    ID3D11Buffer *up_vb = NULL, *up_ib = NULL; unsigned up_vsize = 0, up_isize = 0, up_vat = 0, up_iat = 0; Shown shown; std::deque<Coming> coming; double last_due = 0; bool arrive(double now); bool busy() const { return coming.size() >= 2; } std::map<uint32_t, ID3D11Query *> open_queries;

    explicit Device9(uint32_t i) : id(i) { memset(tex, 0, sizeof tex); memset(st, 0, sizeof st); ib = NULL; decl = NULL; vs = ps = NULL; memset(rt, 0, sizeof rt); memset(rt_part, 0, sizeof rt_part); ds = NULL; ds_part = 0; reset(); }
    ~Device9();
    void reset();
    Thing *get(uint32_t h, int type) { Thing *t = h && h < things.size() ? things[h] : NULL; return t && t->type == type ? t : NULL; }
    void add(uint32_t h, Thing *t) { if (h >= 1u << 22) { delete t; return; } if (h >= things.size()) things.resize(h + 256); if (things[h]) forget(h); things[h] = t; }
    void forget(uint32_t h);
    void set_rs(DWORD s, DWORD v); void clear(const uint32_t *p, unsigned n); bool ready(UINT type); void draw(UINT type, UINT start, UINT count); void draw_indexed(const uint32_t *p); void draw_up(const uint32_t *p, const uint8_t *data, size_t have);
    float point_size(float &mn, float &mx) const;
    void zrange(float &lo, float &hi) const { lo = vp.MinZ >= 0 ? vp.MinZ <= 1 ? vp.MinZ : 1 : 0; hi = vp.MaxZ >= lo + 0.001f ? vp.MaxZ : lo + 0.001f; if (hi > 1) hi = 1; }
    void targets(); Tex *substitute(Tex *first, unsigned fp); void fixed_constants(); void vertex_program(); void pixel_program(); void constants(); void textures(); FixedVS fixed_vs_key(); FixedPS fixed_ps_key(); void stretch(const uint32_t *p); void fill(const uint32_t *p); void present(const uint32_t *p); void read(const uint32_t *p);
    void put_texture(const uint32_t *p, const uint8_t *data, size_t have); void put_buffer(const uint32_t *p, const uint8_t *data, size_t have); bool run(const uint32_t *p, unsigned words, const uint8_t *data, size_t data_size);       /* true: that was the end */
};
static inline float fl(DWORD v) { float f; memcpy(&f, &v, 4); return f; }
static inline DWORD bits(float f) { DWORD v; memcpy(&v, &f, 4); return v; }
float Device9::point_size(float &mn, float &mx) const
{
    mn = fl(rs[D3DRS_POINTSIZE_MIN]); mx = fl(rs[D3DRS_POINTSIZE_MAX]); float s = fl(rs[D3DRS_POINTSIZE]); if (!(mn >= 1)) mn = 1; if (!(mx <= 256)) mx = 256; if (!(s >= 0 && s < 100000)) s = 1; return s < mn ? mn : s > mx ? mx : s;
}
void Device9::reset()
{
    memset(rs, 0, sizeof rs); DWORD *r = rs; r[D3DRS_FILLMODE] = 3; r[D3DRS_SHADEMODE] = 2; r[D3DRS_ZWRITEENABLE] = 1; r[D3DRS_LASTPIXEL] = 1; r[D3DRS_SRCBLEND] = 2; r[D3DRS_DESTBLEND] = 1; r[D3DRS_CULLMODE] = 3; r[D3DRS_ZFUNC] = 4; r[D3DRS_ALPHAFUNC] = 8; r[D3DRS_FOGEND] = r[D3DRS_FOGDENSITY] = bits(1);
    r[D3DRS_STENCILFAIL] = r[D3DRS_STENCILZFAIL] = r[D3DRS_STENCILPASS] = 1; r[D3DRS_STENCILFUNC] = 8; r[D3DRS_STENCILMASK] = r[D3DRS_STENCILWRITEMASK] = r[D3DRS_TEXTUREFACTOR] = 0xffffffff; r[D3DRS_CLIPPING] = r[D3DRS_LIGHTING] = r[D3DRS_COLORVERTEX] = r[D3DRS_LOCALVIEWER] = 1; r[D3DRS_DIFFUSEMATERIALSOURCE] = 1; r[D3DRS_SPECULARMATERIALSOURCE] = 2;
    r[D3DRS_POINTSIZE] = r[D3DRS_POINTSIZE_MIN] = r[D3DRS_POINTSCALE_A] = bits(1); r[D3DRS_POINTSIZE_MAX] = bits(256); r[D3DRS_MULTISAMPLEANTIALIAS] = 1; r[D3DRS_MULTISAMPLEMASK] = 0xffffffff; r[D3DRS_COLORWRITEENABLE] = r[D3DRS_COLORWRITEENABLE1] = r[D3DRS_COLORWRITEENABLE2] = r[D3DRS_COLORWRITEENABLE3] = 15; r[D3DRS_BLENDOP] = r[D3DRS_BLENDOPALPHA] = 1;
    r[D3DRS_CCW_STENCILFAIL] = r[D3DRS_CCW_STENCILZFAIL] = r[D3DRS_CCW_STENCILPASS] = 1; r[D3DRS_CCW_STENCILFUNC] = 8; r[D3DRS_BLENDFACTOR] = 0xffffffff; r[D3DRS_SRCBLENDALPHA] = 2; r[D3DRS_DESTBLENDALPHA] = 1;
    memset(ss, 0, sizeof ss); for (auto &s : ss) { s[1] = s[2] = s[3] = 1; s[5] = s[6] = 1; s[10] = 1; } memset(tss, 0, sizeof tss);
    for (int i = 0; i < 8; i++) { DWORD *t = tss[i]; t[1] = i ? 1 : 4; t[4] = i ? 1 : 2; t[2] = t[5] = 2; t[3] = t[6] = t[26] = t[27] = t[28] = 1; t[11] = i; }
    memset(tex, 0, sizeof tex); for (auto &s : st) { s.b = NULL; s.offset = s.stride = 0; s.freq = 1; } ib = NULL; decl = NULL; vs = ps = NULL; memset(vsf, 0, sizeof vsf); memset(vsi, 0, sizeof vsi); memset(vsb, 0, sizeof vsb); memset(psf, 0, sizeof psf); memset(psi, 0, sizeof psi); memset(psb, 0, sizeof psb);
    memset(tr, 0, sizeof tr); for (auto &m : tr) for (int k = 0; k < 4; k++) m.m[k][k] = 1; lights.clear(); memset(&mat, 0, sizeof mat); memset(&vp, 0, sizeof vp); memset(&sc, 0, sizeof sc); memset(clip, 0, sizeof clip); dirty = D_ALL; dirty_tex = dirty_samp = 0xfffff; vkey.clear(); pkey.clear();
}
void Device9::forget(uint32_t h)
{
    if (h >= things.size() || !things[h]) return; Thing *t = things[h]; things[h] = NULL;
    for (int i = 0; i < 20; i++) if (tex[i] == t) { tex[i] = NULL; dirty_tex |= 1u << i; } for (auto &s : st) if (s.b == t) { s.b = NULL; dirty |= D_VB; } if (ib == t) { ib = NULL; dirty |= D_IB; } if (decl == t) { decl = NULL; dirty |= D_VS; } if (vs == t) { vs = NULL; dirty |= D_VS; } if (ps == t) { ps = NULL; dirty |= D_PS; }
    for (int i = 0; i < 4; i++) if (rt[i] == t) { rt[i] = NULL; dirty |= D_RT; } if (ds == t) { ds = NULL; dirty |= D_RT; } if (used_ds == t) used_ds = NULL; for (auto &x : tw) if (x.of == t) x.of = NULL; if (tw_ds == t) { untwin(); tw_ds = NULL; } delete t;
}
void Device9::set_rs(DWORD s, DWORD v)
{
    if (s > 255 || rs[s] == v) return; rs[s] = v;
    switch (s) {
    case D3DRS_ZENABLE: dirty |= D_DEPTH | D_RT; break; case D3DRS_ZWRITEENABLE: if (ds) for (Tex *t : tex) if (t == ds) dirty |= D_RT; /* fall through */ case D3DRS_ZFUNC: case D3DRS_STENCILFAIL: case D3DRS_STENCILZFAIL: case D3DRS_STENCILPASS: case D3DRS_STENCILFUNC: case D3DRS_STENCILREF: case D3DRS_STENCILMASK: case D3DRS_STENCILWRITEMASK: case D3DRS_TWOSIDEDSTENCILMODE:
    case D3DRS_CCW_STENCILFAIL: case D3DRS_CCW_STENCILZFAIL: case D3DRS_CCW_STENCILPASS: case D3DRS_CCW_STENCILFUNC: dirty |= D_DEPTH; break; case D3DRS_STENCILENABLE: dirty |= D_DEPTH | D_RT; break;
    case D3DRS_FILLMODE: case D3DRS_CULLMODE: case D3DRS_DEPTHBIAS: case D3DRS_SLOPESCALEDEPTHBIAS: case D3DRS_MULTISAMPLEANTIALIAS: case D3DRS_ANTIALIASEDLINEENABLE: case D3DRS_CLIPPING: case D3DRS_SCISSORTESTENABLE: dirty |= D_RAST | D_PS; break;
    case D3DRS_ALPHABLENDENABLE: case D3DRS_SRCBLEND: case D3DRS_DESTBLEND: case D3DRS_BLENDOP: case D3DRS_BLENDFACTOR: case D3DRS_SEPARATEALPHABLENDENABLE: case D3DRS_SRCBLENDALPHA: case D3DRS_DESTBLENDALPHA: case D3DRS_BLENDOPALPHA: case D3DRS_COLORWRITEENABLE: case D3DRS_COLORWRITEENABLE1: case D3DRS_COLORWRITEENABLE2: case D3DRS_COLORWRITEENABLE3: case D3DRS_MULTISAMPLEMASK: dirty |= D_BLEND; break;
    case D3DRS_ADAPTIVETESS_Y: dirty |= D_BLEND | D_PS; break; case D3DRS_SRGBWRITEENABLE: dirty |= D_RT; break;
    case D3DRS_ALPHATESTENABLE: case D3DRS_ALPHAFUNC: case D3DRS_SHADEMODE: dirty |= D_PS; break; case D3DRS_ALPHAREF: case D3DRS_FOGCOLOR: case D3DRS_TEXTUREFACTOR: dirty |= D_PX | D_PF; break;
    case D3DRS_FOGENABLE: case D3DRS_FOGTABLEMODE: case D3DRS_FOGVERTEXMODE: case D3DRS_RANGEFOGENABLE: dirty |= D_PS | D_VS | D_FIX; break; case D3DRS_FOGSTART: case D3DRS_FOGEND: case D3DRS_FOGDENSITY: dirty |= D_PX | D_FIX; break;
    case D3DRS_POINTSIZE: dirty |= D_BLEND; /* fall through */ case D3DRS_POINTSIZE_MIN: case D3DRS_POINTSIZE_MAX: dirty |= D_PS; /* fall through */ case D3DRS_POINTSCALE_A: case D3DRS_POINTSCALE_B: case D3DRS_POINTSCALE_C: dirty |= D_VX | D_FIX; break; case D3DRS_POINTSPRITEENABLE: dirty |= D_PS; break; case D3DRS_CLIPPLANEENABLE: dirty |= D_VS | D_VX; break;
    case D3DRS_SPECULARENABLE: dirty |= D_VS | D_PS; break; case D3DRS_AMBIENT: dirty |= D_FIX; break; case D3DRS_LIGHTING: dirty |= D_VS | D_FIX; break;
    case D3DRS_COLORVERTEX: case D3DRS_LOCALVIEWER: case D3DRS_NORMALIZENORMALS: case D3DRS_DIFFUSEMATERIALSOURCE: case D3DRS_SPECULARMATERIALSOURCE: case D3DRS_AMBIENTMATERIALSOURCE: case D3DRS_EMISSIVEMATERIALSOURCE: case D3DRS_VERTEXBLEND: case D3DRS_INDEXEDVERTEXBLENDENABLE: case D3DRS_POINTSCALEENABLE: dirty |= D_VS | D_FIX; break;
    default: if (s >= D3DRS_WRAP0 && s <= D3DRS_WRAP7) dirty |= D_PS;
    }
}

/* ---- Where to draw ---- */
Tex *Device9::substitute(Tex *first, unsigned fp)       /* a depth buffer as large as the target */
{
    uint64_t k = first->lw(fp) | (uint64_t)first->lh(fp) << 16 | (uint64_t)first->samples << 32 | (uint64_t)(uint32_t)ds->f->depth << 40; Tex *&o = other_ds[k];
    if (!o) {
        o = new Tex; o->kind = 3; o->w = first->lw(fp); o->h = first->lh(fp); o->d = o->levels = 1; o->samples = first->samples; o->usage = D3DUSAGE_DEPTHSTENCIL; o->f = ds->f; if (!o->make()) { delete o; o = NULL; return NULL; }
        ID3D11DepthStencilView *v = o->depth(0); if (v) ctx->ClearDepthStencilView(v, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1, 0);
    }
    return o;
}
/* Direct3D 9 draws into a small target with a large depth buffer, Direct3D 11 wants both to have the same size. So a target as large as the
   depth buffer is used, the picture is copied into its corner before and back after it. */
void Device9::untwin()
{
    if (!twins) return; twins = false; ctx->OMSetRenderTargets(0, NULL, NULL); dirty |= D_RT;
    for (auto &t : tw) { if (t.of && t.of->res && t.big) { D3D11_BOX b = { 0, 0, 0, t.of->lw(t.part), t.of->lh(t.part), 1 }; ctx->CopySubresourceRegion(t.of->res, t.of->sub(t.part), 0, 0, 0, t.big->res, 0, &b); } t.of = NULL; }
}
void Device9::targets()
{
    ID3D11RenderTargetView *v[4] = {}; ID3D11DepthStencilView *z = NULL; Tex *first = NULL; unsigned n = 0, fp = 0, part = ds_part; bool srgb = rs[D3DRS_SRGBWRITEENABLE] & 1, needed = rs[D3DRS_ZENABLE] || rs[D3DRS_STENCILENABLE];
    for (int i = 0; i < 4 && !first; i++) if (rt[i] && rt[i]->res && !rt[i]->f->depth) { first = rt[i]; fp = rt_part[i]; }
    bool other = ds && ds->res && first && (ds->lw(part) != first->lw(fp) || ds->lh(part) != first->lh(fp) || ds->samples != first->samples), big = other && ds->samples == 1 && first->samples == 1 && ds->lw(part) >= first->lw(fp) && ds->lh(part) >= first->lh(fp);
    if (twins) { bool same = big && tw_ds == ds && tw_part == ds_part; for (int i = 0; i < 4 && same; i++) same = tw[i].of == rt[i] && (!rt[i] || tw[i].part == rt_part[i]); if (!same) untwin(); }
    if (big && needed && !twins) {
        ctx->OMSetRenderTargets(0, NULL, NULL); twins = true; tw_ds = ds; tw_part = ds_part;
        for (int i = 0; i < 4; i++) {
            Tex *t = rt[i]; if (!t || !t->res || t->f->depth) { tw[i].of = NULL; if (t) twins = false; continue; } Bytes k; k.add(i); k.add(t->f->f); k.add(ds->lw(part)); k.add(ds->lh(part)); Tex *&o = bigs[k.s];
            if (!o) { o = new Tex; o->kind = 3; o->w = ds->lw(part); o->h = ds->lh(part); o->d = o->levels = 1; o->usage = D3DUSAGE_RENDERTARGET; o->f = t->f; if (!o->make()) { delete o; o = NULL; } } tw[i].of = t; tw[i].part = rt_part[i]; tw[i].big = o; if (!o) { twins = false; continue; }
            D3D11_BOX b = { 0, 0, 0, t->lw(rt_part[i]), t->lh(rt_part[i]), 1 }; ctx->CopySubresourceRegion(o->res, 0, 0, 0, 0, t->res, t->sub(rt_part[i]), &b);
        }
        if (!twins) for (auto &x : tw) x.of = NULL;
    }
    for (int i = 0; i < 4; i++) if (rt[i]) { v[i] = twins ? tw[i].big->target(0, srgb) : rt[i]->target(rt_part[i], srgb); if (v[i]) { n = i + 1; rt[i]->flat_old = true; if (!(rt_part[i] & 15)) rt[i]->old_mips = true; } }
    used_ds = ds; small_ds = false; if (other && !twins) { used_ds = NULL; small_ds = !big; if (needed) { small_ds = true; used_ds = substitute(first, fp); part = 0; } }
    if (used_ds) { bool read = false; if (used_ds == ds) for (Tex *t : tex) if (t == ds) read = true; z = used_ds->depth(part, read && !((rs[D3DRS_ZENABLE] && rs[D3DRS_ZWRITEENABLE]) || rs[D3DRS_STENCILENABLE])); } ctx->OMSetRenderTargets(n, v, z); dirty &= ~D_RT; dirty |= D_DEPTH | D_RAST; dirty_tex = 0xfffff;
}

/* ---- The fixed functions ---- */
static bool perspective(const D3DMATRIX &p) { return p._14 != 0 || p._24 != 0 || p._34 != 0 || p._44 != 1; }
FixedVS Device9::fixed_vs_key()
{
    FixedVS k; memset(&k, 0, sizeof k); if (!decl) return k;
    for (auto &e : decl->e) switch (e.Usage) {
        case D3DDECLUSAGE_NORMAL: if (!e.UsageIndex) k.normal = 1; break; case D3DDECLUSAGE_COLOR: if (e.UsageIndex == 0) k.c0 = 1; else if (e.UsageIndex == 1) k.c1 = 1; break; case D3DDECLUSAGE_PSIZE: k.psize = 1; break; case D3DDECLUSAGE_BLENDWEIGHT: k.weights = 1; break; case D3DDECLUSAGE_BLENDINDICES: k.indices = 1; break;
        case D3DDECLUSAGE_TEXCOORD: if (e.UsageIndex < 8) k.tn[e.UsageIndex] = e.Type == D3DDECLTYPE_FLOAT1 ? 1 : e.Type == D3DDECLTYPE_FLOAT3 ? 3 : e.Type == D3DDECLTYPE_FLOAT4 || e.Type == D3DDECLTYPE_SHORT4 || e.Type == D3DDECLTYPE_FLOAT16_4 || e.Type == D3DDECLTYPE_SHORT4N || e.Type == D3DDECLTYPE_USHORT4N || e.Type == D3DDECLTYPE_UBYTE4 || e.Type == D3DDECLTYPE_UBYTE4N || e.Type == D3DDECLTYPE_D3DCOLOR ? 4 : 2; break;
    }
    k.light = rs[D3DRS_LIGHTING] != 0; k.normalize = rs[D3DRS_NORMALIZENORMALS] != 0; k.local = rs[D3DRS_LOCALVIEWER] != 0; k.spec = rs[D3DRS_SPECULARENABLE] != 0; k.scale = rs[D3DRS_POINTSCALEENABLE] != 0 && prim == D3DPT_POINTLIST; if (prim != D3DPT_POINTLIST) k.psize = 0;
    if (rs[D3DRS_FOGENABLE] && !rs[D3DRS_FOGTABLEMODE]) { k.fog = rs[D3DRS_FOGVERTEXMODE] & 3; k.range = k.fog && rs[D3DRS_RANGEFOGENABLE]; }
    if (rs[D3DRS_COLORVERTEX] && k.light) { static const int s[] = { D3DRS_DIFFUSEMATERIALSOURCE, D3DRS_AMBIENTMATERIALSOURCE, D3DRS_SPECULARMATERIALSOURCE, D3DRS_EMISSIVEMATERIALSOURCE }; for (int i = 0; i < 4; i++) { unsigned m = rs[s[i]] & 3; k.mat[i] = (m == 1 && k.c0) || (m == 2 && k.c1) ? m : 0; } }
    if (k.light) { int n = 0; for (auto &l : lights) if (l.second.on && n < 8) k.lights[n++] = l.second.l.Type; } else k.local = 0;
    unsigned b = rs[D3DRS_VERTEXBLEND]; if (b && b <= 3 && k.weights) k.blend = b + 1; else if (b == D3DVBF_0WEIGHTS && rs[D3DRS_INDEXEDVERTEXBLENDENABLE]) k.blend = 1; if (k.blend && rs[D3DRS_INDEXEDVERTEXBLENDENABLE] && k.indices) k.blend |= 128; if (!k.blend) k.weights = k.indices = 0; if (!(k.blend & 128)) k.indices = 0;
    for (int i = 0; i < 8; i++) {
        if (ps ? false : tss[i][D3DTSS_COLOROP] <= D3DTOP_DISABLE) break; DWORD t = tss[i][D3DTSS_TEXCOORDINDEX], f = tss[i][D3DTSS_TEXTURETRANSFORMFLAGS]; unsigned m = t >> 16 & 7;
        if (ps && !m && !k.tn[t & 7]) continue; k.outs |= 1 << i; k.tci[i] = (t & 7) | m << 4; k.ttf[i] = ((f & 7) > 4 || (f & 7) == 1 ? 0 : f & 7) | (f & D3DTTFF_PROJECTED ? 128 : 0);
    }
    bool n = k.light; for (int i = 0; i < 8; i++) if ((k.outs >> i & 1) && ((k.tci[i] >> 4) == 1 || (k.tci[i] >> 4) >= 3)) n = true; if (!n) k.normal = 0; if (!k.normal) k.normalize = 0;
    for (int i = 0; i < 8; i++) if (k.tn[i]) { bool u = false; for (int j = 0; j < 8; j++) if ((k.outs >> j & 1) && !(k.tci[j] >> 4) && (k.tci[j] & 7) == i) u = true; if (!u) k.tn[i] = 0; }
    return k;
}
FixedPS Device9::fixed_ps_key()
{
    FixedPS k; memset(&k, 0, sizeof k);
    for (int i = 0; i < 8; i++) {
        FixedStage &t = k.s[i]; const DWORD *s = tss[i]; t.cop = s[D3DTSS_COLOROP]; if (t.cop <= D3DTOP_DISABLE) { t.cop = D3DTOP_DISABLE; break; } t.c1 = s[D3DTSS_COLORARG1]; t.c2 = s[D3DTSS_COLORARG2]; t.c0 = s[D3DTSS_COLORARG0]; t.aop = s[D3DTSS_ALPHAOP]; if (!t.aop) t.aop = D3DTOP_DISABLE; t.a1 = s[D3DTSS_ALPHAARG1]; t.a2 = s[D3DTSS_ALPHAARG2]; t.a0 = s[D3DTSS_ALPHAARG0];
        t.temp = (s[D3DTSS_RESULTARG] & 15) == D3DTA_TEMP; Tex *x = tex[i]; t.tex = !x ? 0 : x->kind == 1 ? 3 : x->kind == 2 ? 4 : 2; t.proj = (s[D3DTSS_TEXTURETRANSFORMFLAGS] & D3DTTFF_PROJECTED) != 0;
        if (!x) {       /* a stage that wants a texture that is not there leaves the colour as it is */
            auto is = [](uint8_t a) { return (a & 15) == D3DTA_TEXTURE; };
            if ((is(t.c1) && t.cop != D3DTOP_SELECTARG2) || (is(t.c2) && t.cop != D3DTOP_SELECTARG1)) { t.cop = D3DTOP_SELECTARG1; t.c1 = D3DTA_CURRENT; }
            if (t.aop != D3DTOP_DISABLE && ((is(t.a1) && t.aop != D3DTOP_SELECTARG2) || (is(t.a2) && t.aop != D3DTOP_SELECTARG1))) { t.aop = D3DTOP_SELECTARG1; t.a1 = D3DTA_CURRENT; } t.proj = 0;
        }
        if (t.cop == D3DTOP_BUMPENVMAP || t.cop == D3DTOP_BUMPENVMAPLUMINANCE) { t.aop = D3DTOP_DISABLE; t.a1 = t.a2 = 0; }        /* it only moves the next texture */
        if (t.cop != D3DTOP_MULTIPLYADD && t.cop != D3DTOP_LERP) t.c0 = 0; if (t.aop != D3DTOP_MULTIPLYADD && t.aop != D3DTOP_LERP) t.a0 = 0;
    }
    k.spec = rs[D3DRS_SPECULARENABLE] != 0; return k;
}
static void mul(D3DMATRIX &r, const D3DMATRIX &a, const D3DMATRIX &b) { D3DMATRIX t; for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) t.m[y][x] = a.m[y][0] * b.m[0][x] + a.m[y][1] * b.m[1][x] + a.m[y][2] * b.m[2][x] + a.m[y][3] * b.m[3][x]; r = t; }
static void columns(float (*c)[4], const D3DMATRIX &m, int n) { for (int k = 0; k < n; k++) for (int y = 0; y < 4; y++) c[k][y] = m.m[y][k]; }
void Device9::fixed_constants()
{
    const D3DMATRIX &view = tr[0], &proj = tr[1], &world = tr[10]; D3DMATRIX wv, wvp; mul(wv, world, view); mul(wvp, wv, proj); columns(fix + K_WVP, wvp, 4); columns(fix + K_WV, wv, 3); columns(fix + K_PROJ, proj, 4);
    { /* for normals: the inverse of the matrix, turned */
        const float (*m)[4] = wv.m; float a = m[1][1] * m[2][2] - m[1][2] * m[2][1], b = m[1][2] * m[2][0] - m[1][0] * m[2][2], c = m[1][0] * m[2][1] - m[1][1] * m[2][0], det = m[0][0] * a + m[0][1] * b + m[0][2] * c, q = det ? 1 / det : 0;
        float i[3][3] = { { a * q, (m[0][2] * m[2][1] - m[0][1] * m[2][2]) * q, (m[0][1] * m[1][2] - m[0][2] * m[1][1]) * q }, { b * q, (m[0][0] * m[2][2] - m[0][2] * m[2][0]) * q, (m[0][2] * m[1][0] - m[0][0] * m[1][2]) * q }, { c * q, (m[0][1] * m[2][0] - m[0][0] * m[2][1]) * q, (m[0][0] * m[1][1] - m[0][1] * m[1][0]) * q } };
        if (!det) for (int k = 0; k < 3; k++) for (int y = 0; y < 3; y++) i[k][y] = m[y][k];       /* a flat world: there is no inverse */
        for (int k = 0; k < 3; k++) { for (int y = 0; y < 3; y++) fix[K_N + k][y] = i[k][y]; fix[K_N + k][3] = 0; }       /* the turned inverse, again as columns: its rows */
    }
    auto four = [&](int n, float a, float b, float c, float d) { fix[n][0] = a; fix[n][1] = b; fix[n][2] = c; fix[n][3] = d; }; auto col = [&](int n, const D3DCOLORVALUE &v) { memcpy(fix[n], &v, 16); };
    four(K_MISC, mat.Power, 3, 1e-6f, 1.442695f); float fs = fl(rs[D3DRS_FOGSTART]), fe = fl(rs[D3DRS_FOGEND]); four(K_FOG, fs, fe, fl(rs[D3DRS_FOGDENSITY]), fe != fs ? 1 / (fe - fs) : 0);
    four(K_SCALE, fl(rs[D3DRS_POINTSCALE_A]), fl(rs[D3DRS_POINTSCALE_B]), fl(rs[D3DRS_POINTSCALE_C]), fl(rs[D3DRS_POINTSIZE])); four(K_POINT, fl(rs[D3DRS_POINTSIZE_MIN]), fl(rs[D3DRS_POINTSIZE_MAX]), vp.Height, 0); DWORD am = rs[D3DRS_AMBIENT]; four(K_AMB, (am >> 16 & 255) / 255.f, (am >> 8 & 255) / 255.f, (am & 255) / 255.f, (am >> 24) / 255.f);
    col(K_MDIFF, mat.Diffuse); col(K_MAMB, mat.Ambient); col(K_MSPEC, mat.Specular); col(K_MEMIS, mat.Emissive); int n = 0;
    if (rs[D3DRS_LIGHTING]) for (auto &at : lights) if (at.second.on && n < 8) {
        const D3DLIGHT9 &l = at.second.l; int b = K_LIGHT + n++ * 7; auto dir = [&](const D3DVECTOR &v, float *o, float sign) { float x = v.x * view._11 + v.y * view._21 + v.z * view._31, y = v.x * view._12 + v.y * view._22 + v.z * view._32, z = v.x * view._13 + v.y * view._23 + v.z * view._33, q = sqrtf(x * x + y * y + z * z); q = q > 0 ? sign / q : 0; o[0] = x * q; o[1] = y * q; o[2] = z * q; };
        if (l.Type == D3DLIGHT_DIRECTIONAL) { dir(l.Direction, fix[b], -1); fix[b][3] = 0; } else { const D3DVECTOR &p = l.Position; for (int k = 0; k < 3; k++) fix[b][k] = p.x * view.m[0][k] + p.y * view.m[1][k] + p.z * view.m[2][k] + view.m[3][k]; fix[b][3] = 1; }
        col(b + 1, l.Diffuse); col(b + 2, l.Specular); col(b + 3, l.Ambient); four(b + 4, l.Attenuation0, l.Attenuation1, l.Attenuation2, l.Range); if (l.Attenuation0 == 0 && l.Attenuation1 == 0 && l.Attenuation2 == 0) fix[b + 4][0] = 1; dir(l.Direction, fix[b + 5], 1); fix[b + 5][3] = l.Falloff; float ct = cosf(l.Theta / 2), cp = cosf(l.Phi / 2); four(b + 6, ct, cp, ct > cp ? 1 / (ct - cp) : 1e6f, 1e-6f);
    }
    for (int i = 0; i < 8; i++) if (tss[i][D3DTSS_TEXTURETRANSFORMFLAGS] & 7) columns(fix + K_TEX + i * 4, tr[2 + i], 4);
    if (rs[D3DRS_VERTEXBLEND] || rs[D3DRS_INDEXEDVERTEXBLENDENABLE]) { int m = rs[D3DRS_INDEXEDVERTEXBLENDENABLE] ? BLENDS : 4; for (int i = 0; i < m; i++) { D3DMATRIX t; mul(t, tr[10 + i], view); columns(fix + K_BLEND + i * 3, t, 3); } }
}

/* ---- Programs for the next drawing ---- */
void Device9::vertex_program()
{
    RasterStates r; r.TCIMapping = ShaderConv::TCIMASK_PASSTHRU; r.FillMode = D3DFILL_SOLID; r.ShadeMode = D3DSHADE_GOURAUD; r.PrimitiveType = D3DPT_TRIANGLELIST; r.AlphaFunc = D3DCMP_ALWAYS; flat = decl && decl->flat; Bytes b; uint8_t kind = flat ? 2 : vs ? 0 : 1; b.add(kind);
    if (!flat) r.UserClipPlanes = rs[D3DRS_CLIPPLANEENABLE] & 63; for (int i = 16; i < 20; i++) if (tex[i] && tex[i]->shadow) r.HardwareShadowMappingRequiredVS |= 1 << (i - 16);
    b.add(decl ? decl->serial : 0u); b.add((uint32_t)r.UserClipPlanes); b.add((uint32_t)r.HardwareShadowMappingRequiredVS); FixedVS k; if (kind == 1) { k = fixed_vs_key(); b.add(k); dirty |= D_FIX; } else if (kind == 0) b.add(vs->serial);
    UINT f[16]; bool inst = false; for (int i = 0; i < 16; i++) { f[i] = st[i].freq; if (f[i] & D3DSTREAMSOURCE_INSTANCEDATA) inst = true; } if (inst) b.add(f, sizeof f); dirty &= ~D_VS; if (b.s == vkey) return; vkey = b.s;
    VVar *&v = all_vs[b.s]; if (!v) { static const std::vector<D3DVERTEXELEMENT9> none; if (kind == 1) { std::vector<DWORD> c = fixed_vs(k); v = make_vs(&c, decl ? decl->e : none, r, f); } else v = make_vs(kind == 2 ? NULL : &vs->code, decl ? decl->e : none, r, f); }
    if (vv != v) { vv = v; ctx->VSSetShader(v->vs, NULL, 0); ctx->IASetInputLayout(v->il); dirty |= D_PS | D_VF | D_VI | D_VBO | D_RAST; }
}
static uint64_t samplers_of(const std::vector<DWORD> &c)       /* which textures a pixel program reads; from bit 16 on two bits for each: 0 flat, 1 with six sides, 2 with depth */
{
    uint64_t m = 0; unsigned major = c[0] >> 8 & 255; size_t i = 1;
    while (i < c.size() && c[i] != 0xffff) {
        unsigned op = c[i] & 0xffff; if (op == 0xfffe) { i += 1 + (c[i] >> 16 & 0x7fff); continue; }
        if (major >= 2) { unsigned n = c[i] >> 24 & 15; if (op == D3DSIO_DCL && i + 2 < c.size() && Asm::reg(D3DSPR_SAMPLER, 0) == (c[i + 2] & 0xf0001800)) { unsigned at = c[i + 2] & 15, t = c[i + 1] >> 27 & 15; m |= 1u << at; if (t > 2) m |= (uint64_t)(t - 2) << (16 + at * 2); } i += 1 + n; }
        else { if (op == D3DSIO_DEF) { i += 6; continue; } if (i + 1 < c.size() && (op == D3DSIO_TEX || (op >= D3DSIO_TEXBEM && op <= D3DSIO_TEXDEPTH && op != D3DSIO_DEF) || op == D3DSIO_TEXDP3TEX)) m |= 1u << (c[i + 1] & 7); i++; while (i < c.size() && (c[i] & 0x80000000)) i++; }
    }
    return m;
}
void Device9::pixel_program()
{
    RasterStates r; Bytes b; bool points = prim == D3DPT_POINTLIST, fillp = rs[D3DRS_FILLMODE] == D3DFILL_POINT && prim >= D3DPT_TRIANGLELIST; static std::unordered_map<uint32_t, uint64_t> masks; r.TCIMapping = ShaderConv::TCIMASK_PASSTHRU; uint64_t all; unsigned used, version = ps ? ps->version() : 0x200; FixedPS k;
    if (ps) { auto it = masks.find(ps->serial); if (it == masks.end()) it = masks.emplace(ps->serial, samplers_of(ps->code)).first; all = it->second; } else { k = fixed_ps_key(); all = 0; for (int i = 0; i < 8 && k.s[i].cop != D3DTOP_DISABLE; i++) if (k.s[i].tex) all |= 1u << i | (uint64_t)(k.s[i].tex - 2) << (16 + i * 2); }
    used = all & 0xffff; samplers_of_ps = used; kinds_of_ps = all >> 16; if (version < 0x200) { kinds_of_ps = 0; for (int i = 0; i < 8; i++) if (tex[i] && tex[i]->kind < 3) kinds_of_ps |= tex[i]->kind << (i * 2); }       /* old programs do not say what kind of texture they want */
    if (flat && version < 0x300) { r.TCIMapping = 0; for (int i = 0; i < 8; i++) r.TCIMapping |= (tss[i][D3DTSS_TEXCOORDINDEX] & 7) << (i * 4); }
    for (int i = 0; i < 16; i++) if (used >> i & 1) { unsigned kind = kinds_of_ps >> (i * 2) & 3; r.PSSamplers[i].TextureType = kind == 1 ? ShaderConv::TEXTURETYPE_CUBE : kind == 2 ? ShaderConv::TEXTURETYPE_VOLUME : ShaderConv::TEXTURETYPE_2D; Tex *t = tex[i]; if (!t) continue; if (t->shadow) r.HardwareShadowMappingRequiredPS |= 1u << i; r.SamplerSwizzleMask |= (uint32_t)t->f->swz << (i * 2); }
    for (int i = 0; i < 8; i++) r.PSSamplers[i].TexCoordWrap = rs[D3DRS_WRAP0 + i] & 15; if (version < 0x104) for (int i = 0; i < 4; i++) if (tss[i][D3DTSS_TEXTURETRANSFORMFLAGS] & D3DTTFF_PROJECTED) r.ProjectedTCsMask |= 1u << i;
    r.FillMode = fillp ? D3DFILL_POINT : D3DFILL_SOLID; r.ShadeMode = rs[D3DRS_SHADEMODE] == D3DSHADE_FLAT ? D3DSHADE_FLAT : D3DSHADE_GOURAUD; r.PrimitiveType = points ? D3DPT_POINTLIST : D3DPT_TRIANGLELIST; r.PointSpriteEnable = (points || fillp) && rs[D3DRS_POINTSPRITEENABLE]; { float mn, mx; r.PointSizeEnable = points && point_size(mn, mx) > 1; } r.HasTLVertices = flat;
    bool cover = rs[D3DRS_ADAPTIVETESS_Y] == MAKEFOURCC('A', 'T', 'O', 'C') || rs[D3DRS_POINTSIZE] == MAKEFOURCC('A', '2', 'M', '1'); r.AlphaTestEnable = rs[D3DRS_ALPHATESTENABLE] && !cover && rs[D3DRS_ALPHAFUNC] != D3DCMP_ALWAYS; r.AlphaFunc = r.AlphaTestEnable ? rs[D3DRS_ALPHAFUNC] & 15 : D3DCMP_ALWAYS;
    r.FogEnable = rs[D3DRS_FOGENABLE] && version < 0x300; if (r.FogEnable) { r.FogTableMode = rs[D3DRS_FOGTABLEMODE] & 3; r.WFogEnable = r.FogTableMode && perspective(tr[1]); }
    for (auto &x : r.PSSamplers) x.Value &= 63;        /* the two bits without a name were never set, and each of their values was another program */
    /* points with a size, and coordinates that go around, need a program in between */
    bool wrap = false; for (unsigned i = 0, m = vv->out.TexCoords; i < 8; i++) if ((m >> i & 1) && r.PSSamplers[i].TexCoordWrap) wrap = true; GVar *g = NULL;
    if (fillp || wrap || ((r.PointSizeEnable || r.PointSpriteEnable || vv->out.PointSize) && points)) { Bytes q; q.add(vv->out_id); q.add(&r, sizeof r); auto &x = all_gs[q.s]; if (!x) x = make_gs(r, vv->out); if (x->ok) g = x; }
    if (g != gv) { gv = g; ctx->GSSetShader(g ? g->gs : NULL, NULL, 0); dirty |= D_VX; }
    const VSOutputDecls &from = g ? g->out : vv->out; uint32_t from_id = g ? g->out_id : vv->out_id; uint8_t kind = ps ? 0 : 1; b.add(kind); if (ps) b.add(ps->serial); else b.add(k); b.add(from_id); b.add(&r, sizeof r); dirty &= ~D_PS; if (b.s == pkey) return; pkey = b.s;
    PVar *&v = all_ps[b.s]; if (!v) { if (ps) v = make_ps(ps->code, r, from); else { std::vector<DWORD> c = fixed_ps(k); v = make_ps(c, r, from, true); } } if (pv != v) { pv = v; ctx->PSSetShader(v->ps, NULL, 0); dirty |= D_PF | D_PI | D_PB; }
}
static void with_own(float *to, unsigned regs, const ShaderConv::ShaderConsts &own) { for (auto &c : own) if (c.RegIndex / 4 < regs) memcpy(to + c.RegIndex / 4 * 4, c.Value, 16); }
void Device9::constants()
{
    if ((dirty & D_FIX) && !vs && !flat) { fixed_constants(); dirty |= D_VF; } dirty &= ~D_FIX; float t[256][4];
    if (dirty & (D_VF | D_VI | D_VBO)) {
        if ((dirty & D_VF) && vv->nf) { unsigned n = vv->nf / 4; if (n > 256) n = 256; memcpy(t, vs ? vsf : fix, n * 16); with_own(t[0], n, vv->own[0]); ID3D11Buffer *b = cvf.put(t, n * 16); ctx->VSSetConstantBuffers(0, 1, &b); }
        if ((dirty & D_VI) && vv->ni) { memcpy(t, vsi, sizeof vsi); with_own(t[0], 16, vv->own[1]); ID3D11Buffer *b = cvi.put(t, sizeof vsi); ctx->VSSetConstantBuffers(1, 1, &b); }
        if ((dirty & D_VBO) && vv->nb) { memcpy(t, vsb, sizeof vsb); for (auto &c : vv->own[2]) if (c.RegIndex < 16) memcpy((BOOL *)t + c.RegIndex, c.Value, 4); ID3D11Buffer *b = cvb.put(t, sizeof vsb); ctx->VSSetConstantBuffers(2, 1, &b); }
    }
    if (dirty & (D_PF | D_PI | D_PB)) {
        if ((dirty & D_PF) && pv->nf) {
            unsigned n = pv->nf / 4; if (n > 224) n = 224; if (ps) memcpy(t, psf, n * 16); else { memset(t, 0, sizeof(float) * 4 * P_COUNT); auto col = [&](int k, DWORD c) { for (int i = 0; i < 4; i++) t[k][i] = (c >> (i == 3 ? 24 : 16 - i * 8) & 255) / 255.f; }; col(P_FACTOR, rs[D3DRS_TEXTUREFACTOR]); for (int i = 0; i < 8; i++) { col(P_CONST + i, tss[i][D3DTSS_CONSTANT]); for (int k = 0; k < 4; k++) t[P_BUMP + i][k] = fl(tss[i][D3DTSS_BUMPENVMAT00 + k]); t[P_LUM + i][0] = fl(tss[i][D3DTSS_BUMPENVLSCALE]); t[P_LUM + i][1] = fl(tss[i][D3DTSS_BUMPENVLOFFSET]); } }
            with_own(t[0], n, pv->own[0]); ID3D11Buffer *b = cpf.put(t, n * 16); ctx->PSSetConstantBuffers(0, 1, &b);
        }
        if ((dirty & D_PI) && pv->ni) { memcpy(t, psi, sizeof psi); with_own(t[0], 16, pv->own[1]); ID3D11Buffer *b = cpi.put(t, sizeof psi); ctx->PSSetConstantBuffers(1, 1, &b); }
        if ((dirty & D_PB) && pv->nb) { memcpy(t, psb, sizeof psb); for (auto &c : pv->own[2]) if (c.RegIndex < 16) memcpy((BOOL *)t + c.RegIndex, c.Value, 4); ID3D11Buffer *b = cpb.put(t, sizeof psb); ctx->PSSetConstantBuffers(2, 1, &b); }
    }
    if (dirty & D_VX) {
        ShaderConv::VSCBExtension x; memset(&x, 0, sizeof x); float w = vp.Width ? vp.Width : 1, h = vp.Height ? vp.Height : 1, lo, hi; zrange(lo, hi); float z = hi - lo; x.vViewPortScale[0] = 1 / w; x.vViewPortScale[1] = -1 / h; float mn, mx, s = point_size(mn, mx); x.vPointSize[0] = s; x.vPointSize[1] = mn; x.vPointSize[2] = mx;
        x.vScreenToClipOffset[0] = .5f - (w / 2 + vp.X); x.vScreenToClipOffset[1] = .5f - (h / 2 + vp.Y); x.vScreenToClipOffset[2] = -lo; x.vScreenToClipScale[0] = 2 / w; x.vScreenToClipScale[1] = -2 / h; x.vScreenToClipScale[2] = z != 0 ? 1 / z : 0;
        for (int i = 0; i < 6; i++) {
            if (vs) memcpy(x.vClipPlanes[i], clip[i], 16);       /* with a program the planes are in the space behind it */
            else if (rs[D3DRS_CLIPPLANEENABLE] >> i & 1) {       /* else in the space of the world: turn them with the inverse of view x projection */
                D3DMATRIX m, inv; mul(m, tr[0], tr[1]); double a[4][8]; for (int y = 0; y < 4; y++) for (int k = 0; k < 8; k++) a[y][k] = k < 4 ? m.m[y][k] : k - 4 == y; for (int c = 0; c < 4; c++) { int p = c; for (int y = c + 1; y < 4; y++) if (fabs(a[y][c]) > fabs(a[p][c])) p = y; if (p != c) for (int k = 0; k < 8; k++) std::swap(a[p][k], a[c][k]); double q = a[c][c]; if (q == 0) break; for (int k = 0; k < 8; k++) a[c][k] /= q; for (int y = 0; y < 4; y++) if (y != c) { double f = a[y][c]; for (int k = 0; k < 8; k++) a[y][k] -= f * a[c][k]; } }
                for (int k = 0; k < 4; k++) { double v = 0; for (int y = 0; y < 4; y++) v += a[k][4 + y] * clip[i][y]; x.vClipPlanes[i][k] = (float)v; } (void)inv;
            }
        }
        ID3D11Buffer *b = cvx.put(&x, sizeof x); ctx->VSSetConstantBuffers(3, 1, &b); if (gv) ctx->GSSetConstantBuffers(3, 1, &b);
    }
    if (dirty & D_PX) {
        ShaderConv::PSCBExtension x; DWORD c = rs[D3DRS_FOGCOLOR]; for (int i = 0; i < 3; i++) x.vFogColor[i] = (c >> (16 - i * 8) & 255) / 255.f; x.fAlphaRef = (rs[D3DRS_ALPHAREF] & 255) / 255.f; x.fFogStart = fl(rs[D3DRS_FOGSTART]); x.fFogEnd = fl(rs[D3DRS_FOGEND]); x.fFogDensity = fl(rs[D3DRS_FOGDENSITY]); x.fFogDistInv = x.fFogEnd != x.fFogStart ? 1 / (x.fFogEnd - x.fFogStart) : 0;
        ID3D11Buffer *b = cpx.put(&x, sizeof x); ctx->PSSetConstantBuffers(3, 1, &b);
    }
    if (dirty & D_PX2) { ShaderConv::PSCBExtension2 x; memset(&x, 0, sizeof x); for (int i = 0; i < 8; i++) { for (int k = 0; k < 4; k++) x.vBumpEnvMat[i][k] = fl(tss[i][D3DTSS_BUMPENVMAT00 + k]); x.vBumpEnvL[i][0] = fl(tss[i][D3DTSS_BUMPENVLSCALE]); x.vBumpEnvL[i][1] = fl(tss[i][D3DTSS_BUMPENVLOFFSET]); } ID3D11Buffer *b = cpx2.put(&x, sizeof x); ctx->PSSetConstantBuffers(4, 1, &b); }
    dirty &= ~(D_VF | D_VI | D_VBO | D_PF | D_PI | D_PB | D_VX | D_PX | D_PX2);
}
static ID3D11ShaderResourceView *nothing(unsigned kind)         /* black, where a program wants a texture that is not there */
{
    static ID3D11ShaderResourceView *v[3]; if (kind > 2) kind = 0; if (v[kind]) return v[kind]; static const uint32_t black[1] = { 0xff000000 }; D3D11_SUBRESOURCE_DATA d[6]; for (auto &x : d) { x.pSysMem = black; x.SysMemPitch = x.SysMemSlicePitch = 4; } ID3D11Resource *r = NULL;
    if (kind == 2) { D3D11_TEXTURE3D_DESC t = { 1, 1, 1, 1, F_(B8G8R8A8_UNORM), D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE }; dev->CreateTexture3D(&t, d, (ID3D11Texture3D **)&r); } else { D3D11_TEXTURE2D_DESC t = { 1, 1, 1, kind ? 6u : 1u, F_(B8G8R8A8_UNORM), { 1, 0 }, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, kind ? (UINT)D3D11_RESOURCE_MISC_TEXTURECUBE : 0 }; dev->CreateTexture2D(&t, d, (ID3D11Texture2D **)&r); }
    if (r) { dev->CreateShaderResourceView(r, NULL, &v[kind]); r->Release(); } return v[kind];
}
void Device9::textures()
{
    unsigned need = samplers_of_ps | 0xf0000;
    for (unsigned m = dirty_tex & need; m; m &= m - 1) {
        unsigned i = __builtin_ctz(m); Tex *t = tex[i]; ID3D11ShaderResourceView *v = NULL;
        if (t) { bool bound = t == used_ds && ((rs[D3DRS_ZWRITEENABLE] && rs[D3DRS_ZENABLE]) || rs[D3DRS_STENCILENABLE]); for (Tex *r : rt) if (r == t && t->levels == 1 && t->kind != 1) bound = true; if (!bound) { t->use_for_reading(); v = t->view(ss[i][D3DSAMP_SRGBTEXTURE] & 1); } }
        if (!v && i < 16) v = nothing(kinds_of_ps >> (i * 2) & 3); if (i < 16) ctx->PSSetShaderResources(i, 1, &v); else ctx->VSSetShaderResources(i - 16, 1, &v); dirty_tex &= ~(1u << i);
    }
    for (unsigned m = dirty_samp & need; m; m &= m - 1) {
        unsigned i = __builtin_ctz(m); const DWORD *s = ss[i]; SampKey k; memset(&k, 0, sizeof k); k.u = s[1]; k.v = s[2]; k.w = s[3]; k.border = s[4]; k.mag = s[5]; k.min = s[6]; k.mip = s[7]; k.bias = fl(s[8]); if (!(k.bias > -100 && k.bias < 100)) k.bias = 0; k.top = k.mip == D3DTEXF_NONE ? 0 : s[9]; if (tex[i] && tex[i]->lod > k.top) k.top = tex[i]->lod; k.aniso = k.min == D3DTEXF_ANISOTROPIC || k.mag == D3DTEXF_ANISOTROPIC ? s[10] : 1; k.compare = tex[i] && tex[i]->shadow; if (k.u != 4 && k.v != 4 && k.w != 4) k.border = 0;
        ID3D11SamplerState *x = samp_state(k); if (i < 16) ctx->PSSetSamplers(i, 1, &x); else ctx->VSSetSamplers(i - 16, 1, &x); dirty_samp &= ~(1u << i);
    }
}

/* ---- Drawing ---- */
bool Device9::ready(UINT type)
{
    if (type != prim) { bool a = type == D3DPT_POINTLIST, b = prim == D3DPT_POINTLIST, c = type >= D3DPT_TRIANGLELIST, d = prim >= D3DPT_TRIANGLELIST; prim = type; if (a != b || (c != d && rs[D3DRS_FILLMODE] == D3DFILL_POINT)) dirty |= D_PS | (vs ? 0 : D_VS); }
    if (dirty & D_RT) targets(); if (dirty & D_VS) vertex_program(); if (!vv || !vv->ok) return false; if (dirty & D_PS) pixel_program(); if (!pv || !pv->ok) return false;
    if (dirty & D_VP) { D3D11_VIEWPORT v = { (float)vp.X, (float)vp.Y, (float)vp.Width, (float)vp.Height, 0, 1 }; zrange(v.MinDepth, v.MaxDepth); ctx->RSSetViewports(1, &v); dirty &= ~D_VP; }
    if (dirty & D_SC) { ctx->RSSetScissorRects(1, &sc); dirty &= ~D_SC; }
    if (dirty & D_BLEND) {
        BlendKey k; memset(&k, 0, sizeof k); k.on = rs[D3DRS_ALPHABLENDENABLE] != 0; k.src = k.srca = 2; k.dst = k.dsta = 1; k.op = k.opa = 1;
        if (k.on) { auto b = [](DWORD v, int d) { return v < 1 || v > 17 ? d : (int)v; }; k.src = b(rs[D3DRS_SRCBLEND], 2); k.dst = b(rs[D3DRS_DESTBLEND], 1); if (k.src == 12) { k.src = 5; k.dst = 6; } else if (k.src == 13) { k.src = 6; k.dst = 5; } k.op = rs[D3DRS_BLENDOP] - 1 < 5 ? rs[D3DRS_BLENDOP] : 1; if (rs[D3DRS_SEPARATEALPHABLENDENABLE]) { k.srca = b(rs[D3DRS_SRCBLENDALPHA], 2); k.dsta = b(rs[D3DRS_DESTBLENDALPHA], 1); k.opa = rs[D3DRS_BLENDOPALPHA] - 1 < 5 ? rs[D3DRS_BLENDOPALPHA] : 1; } else { k.srca = k.src; k.dsta = k.dst; k.opa = k.op; } }
        k.cover = rs[D3DRS_ADAPTIVETESS_Y] == MAKEFOURCC('A', 'T', 'O', 'C') || rs[D3DRS_POINTSIZE] == MAKEFOURCC('A', '2', 'M', '1'); k.mask[0] = rs[D3DRS_COLORWRITEENABLE] & 15; k.mask[1] = rs[D3DRS_COLORWRITEENABLE1] & 15; k.mask[2] = rs[D3DRS_COLORWRITEENABLE2] & 15; k.mask[3] = rs[D3DRS_COLORWRITEENABLE3] & 15; DWORD c = rs[D3DRS_BLENDFACTOR]; float f[4] = { (c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f, (c >> 24) / 255.f };
        ctx->OMSetBlendState(blend_state(k), f, rs[D3DRS_MULTISAMPLEMASK]); dirty &= ~D_BLEND;
    }
    if (dirty & D_DEPTH) {
        DepthKey k; memset(&k, 0, sizeof k); k.z = used_ds && rs[D3DRS_ZENABLE]; k.write = k.z && rs[D3DRS_ZWRITEENABLE]; k.func = k.z && rs[D3DRS_ZFUNC] - 1 < 8 ? rs[D3DRS_ZFUNC] : 8; k.st = used_ds && rs[D3DRS_STENCILENABLE]; auto o = [](DWORD v) { return (uint8_t)(v < 1 || v > 8 ? 1 : v); }; auto f = [](DWORD v) { return (uint8_t)(v < 1 || v > 8 ? 8 : v); }; k.fail = k.zfail = k.pass = k.cfail = k.czfail = k.cpass = 1; k.sfunc = k.cfunc = 8;
        if (k.st) { k.fail = o(rs[D3DRS_STENCILFAIL]); k.zfail = o(rs[D3DRS_STENCILZFAIL]); k.pass = o(rs[D3DRS_STENCILPASS]); k.sfunc = f(rs[D3DRS_STENCILFUNC]); k.mask = rs[D3DRS_STENCILMASK]; k.wmask = rs[D3DRS_STENCILWRITEMASK]; k.two = rs[D3DRS_TWOSIDEDSTENCILMODE] != 0; if (k.two) { k.cfail = o(rs[D3DRS_CCW_STENCILFAIL]); k.czfail = o(rs[D3DRS_CCW_STENCILZFAIL]); k.cpass = o(rs[D3DRS_CCW_STENCILPASS]); k.cfunc = f(rs[D3DRS_CCW_STENCILFUNC]); } }
        ctx->OMSetDepthStencilState(depth_state(k), rs[D3DRS_STENCILREF] & 255); dirty &= ~D_DEPTH;
    }
    if (dirty & D_RAST) {
        RastKey k; memset(&k, 0, sizeof k); k.fill = rs[D3DRS_FILLMODE] == D3DFILL_WIREFRAME ? 2 : 3; k.cull = rs[D3DRS_CULLMODE]; k.clip = !flat || (used_ds && rs[D3DRS_ZENABLE]);       /* places on the screen are cut off only where depth counts; D3DRS_CLIPPING changes nothing */ k.scissor = rs[D3DRS_SCISSORTESTENABLE] != 0; k.ms = rs[D3DRS_MULTISAMPLEANTIALIAS] != 0; k.aa = rs[D3DRS_ANTIALIASEDLINEENABLE] != 0; k.bias = fl(rs[D3DRS_DEPTHBIAS]); k.slope = fl(rs[D3DRS_SLOPESCALEDEPTHBIAS]); if (!(k.bias > -1000 && k.bias < 1000)) k.bias = 0; if (!(k.slope > -1000 && k.slope < 1000)) k.slope = 0;
        k.depth_bits = used_ds ? used_ds->f->depth == F_(D16_UNORM) ? 16 : used_ds->f->depth == F_(D32_FLOAT) ? 32 : 24 : 24; ctx->RSSetState(rast_state(k)); dirty &= ~D_RAST;
    }
    if (dirty & D_VB) { ID3D11Buffer *b[16]; UINT s[16], o[16]; for (int i = 0; i < 16; i++) { Buf *v = st[i].b; if (v && v->old) v->clear(); b[i] = v ? v->b : NULL; s[i] = st[i].stride; o[i] = st[i].offset + (v ? v->at : 0); } ctx->IASetVertexBuffers(0, 16, b, s, o); dirty &= ~D_VB; }
    constants(); if ((dirty_tex | dirty_samp) & (samplers_of_ps | 0xf0000)) textures(); return true;
}
static D3D11_PRIMITIVE_TOPOLOGY topology(UINT t) { static const uint8_t m[] = { 0, 1, 2, 3, 4, 5, 4 }; static UINT last = ~0u; return (D3D11_PRIMITIVE_TOPOLOGY)m[t < 7 ? t : 0]; }
static unsigned corners(UINT t, unsigned n) { switch (t) { case D3DPT_POINTLIST: return n; case D3DPT_LINELIST: return n * 2; case D3DPT_LINESTRIP: return n + 1; case D3DPT_TRIANGLELIST: return n * 3; case D3DPT_TRIANGLESTRIP: case D3DPT_TRIANGLEFAN: return n + 2; } return 0; }
static ID3D11Buffer *fan_indices(unsigned n)        /* 1 2 0, 2 3 0, ...: the first corner of each triangle gives the colour with flat shading */
{
    static ID3D11Buffer *b; static unsigned have; if (n <= have) return b; if (n > 60000) return NULL; drop(b); have = n < 1000 ? 1000 : 60000; std::vector<uint16_t> v(have * 3); for (unsigned i = 0; i < have; i++) { v[i * 3] = i + 1; v[i * 3 + 1] = i + 2; v[i * 3 + 2] = 0; }
    D3D11_BUFFER_DESC d = { (UINT)(v.size() * 2), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER }; D3D11_SUBRESOURCE_DATA s = { v.data() }; dev->CreateBuffer(&d, &s, &b); return b;
}
static unsigned instances(const Device9 &d) { return d.st[0].freq & D3DSTREAMSOURCE_INDEXEDDATA ? d.st[0].freq & 0x3fffffff : 1; }
void Device9::draw(UINT type, UINT start, UINT count)
{
    if (type < 1 || type > 6 || !ready(type)) return; ctx->IASetPrimitiveTopology(topology(type));
    if (type == D3DPT_TRIANGLEFAN) { ID3D11Buffer *b = fan_indices(count); if (!b) return; ctx->IASetIndexBuffer(b, F_(R16_UINT), 0); ctx->DrawIndexed(count * 3, 0, start); dirty |= D_IB; } else ctx->Draw(corners(type, count), start);
}
static ID3D11Buffer *up_room(ID3D11Buffer *&b, unsigned &size, unsigned &at, unsigned n, unsigned align, UINT bind, const void *p, unsigned *off)     /* a ring for vertices that come with the drawing */
{
    if (n > size) { drop(b); size = n > 1 << 20 ? n * 2 : 1 << 20; at = 0; D3D11_BUFFER_DESC d = { size, D3D11_USAGE_DYNAMIC, bind, D3D11_CPU_ACCESS_WRITE }; if (FAILED(dev->CreateBuffer(&d, NULL, &b))) { size = 0; return NULL; } }
    at = (at + align - 1) / align * align; bool again = at + n > size || at == 0; if (again) at = 0; D3D11_MAPPED_SUBRESOURCE m; if (FAILED(ctx->Map(b, 0, again ? D3D11_MAP_WRITE_DISCARD : D3D11_MAP_WRITE_NO_OVERWRITE, 0, &m))) return NULL; memcpy((char *)m.pData + at, p, n); ctx->Unmap(b, 0); *off = at; at += n; return b;
}
void Device9::draw_indexed(const uint32_t *p)
{
    UINT type = p[0], start = p[4], count = p[5]; INT base = p[1]; if (type < 2 || type > 6 || !ib || !ready(type)) return; ctx->IASetPrimitiveTopology(topology(type)); bool four = ib->isize == 4;
    if (type == D3DPT_TRIANGLEFAN) {
        std::vector<uint32_t> v(count * 3); size_t n = ib->copy.size() / ib->isize; auto at = [&](unsigned i) { i += start; return i >= n ? 0u : four ? ((uint32_t *)ib->copy.data())[i] : ((uint16_t *)ib->copy.data())[i]; }; for (unsigned i = 0; i < count; i++) { v[i * 3] = at(i + 1); v[i * 3 + 1] = at(i + 2); v[i * 3 + 2] = at(0); }
        unsigned off; ID3D11Buffer *b = up_room(up_ib, up_isize, up_iat, v.size() * 4, 4, D3D11_BIND_INDEX_BUFFER, v.data(), &off); if (!b) return; ctx->IASetIndexBuffer(b, F_(R32_UINT), off); ctx->DrawIndexed(count * 3, 0, base); dirty |= D_IB; return;
    }
    if (dirty & D_IB) { if (ib->old) ib->clear(); ctx->IASetIndexBuffer(ib->b, four ? F_(R32_UINT) : F_(R16_UINT), ib->at); dirty &= ~D_IB; } unsigned n = instances(*this); if (n > 1 || (st[0].freq & D3DSTREAMSOURCE_INDEXEDDATA)) ctx->DrawIndexedInstanced(corners(type, count), n, start, base, 0); else ctx->DrawIndexed(corners(type, count), start, base);
}
void Device9::draw_up(const uint32_t *p, const uint8_t *data, size_t have)
{
    UINT type = p[0], count = p[1], stride = p[2], vb = p[3], ibn = p[4], is = p[5]; if (type < 1 || type > 6 || (size_t)vb + ibn > have || !stride || !ready(type)) return; unsigned off, ioff; ID3D11Buffer *b = up_room(up_vb, up_vsize, up_vat, vb, 16, D3D11_BIND_VERTEX_BUFFER, data, &off); if (!b) return;
    ctx->IASetVertexBuffers(0, 1, &b, &stride, &off); dirty |= D_VB; ctx->IASetPrimitiveTopology(topology(type)); if (!is) { if (type == D3DPT_TRIANGLEFAN) { ID3D11Buffer *f = fan_indices(count); if (!f) return; ctx->IASetIndexBuffer(f, F_(R16_UINT), 0); ctx->DrawIndexed(count * 3, 0, 0); dirty |= D_IB; } else ctx->Draw(corners(type, count), 0); return; }
    unsigned c = corners(type, count); if (c * is > ibn) return; std::vector<uint32_t> v(type == D3DPT_TRIANGLEFAN ? count * 3 : c); auto at = [&](unsigned i) { uint32_t x = is == 4 ? ((const uint32_t *)(data + vb))[i] : ((const uint16_t *)(data + vb))[i]; return x - p[6]; };       /* the vertices begin with the smallest one that is used */
    if (type == D3DPT_TRIANGLEFAN) for (unsigned i = 0; i < count; i++) { v[i * 3] = at(i + 1); v[i * 3 + 1] = at(i + 2); v[i * 3 + 2] = at(0); } else for (unsigned i = 0; i < c; i++) v[i] = at(i);
    ID3D11Buffer *q = up_room(up_ib, up_isize, up_iat, v.size() * 4, 4, D3D11_BIND_INDEX_BUFFER, v.data(), &ioff); if (!q) return; ctx->IASetIndexBuffer(q, F_(R32_UINT), ioff); ctx->DrawIndexed(v.size(), 0, 0); dirty |= D_IB;
}

/* ---- Rectangles of our own: for clearing a part, copying with another size and the picture for the screen ---- */
struct Quad { ID3D11VertexShader *vs = NULL; ID3D11InputLayout *il = NULL; ID3D11PixelShader *copy = NULL, *colour = NULL; ID3D11Buffer *vb = NULL; unsigned size = 0, at = 0; CBuf c, x; bool tried = false; };
static Quad quad;
static bool quad_make()
{
    if (quad.tried) return quad.vs && quad.copy && quad.colour; quad.tried = true; Asm v(D3DVS_VERSION(2, 0)); v.dcl(D3DDECLUSAGE_POSITION, 0, Asm::V(0)); v.dcl(D3DDECLUSAGE_TEXCOORD, 0, Asm::V(1)); v.mov(Asm::d(Asm::oPos()), Asm::s(Asm::V(0))); v.mov(Asm::d(Asm::oT(0)), Asm::s(Asm::V(1))); v.end();
    Asm p(D3DPS_VERSION(2, 0)); p.op(D3DSIO_DCL, { 0x80000000u, Asm::d(Asm::T(0)) }); p.dcl_tex(2, 0); p.op(D3DSIO_TEX, { Asm::d(Asm::R(0)), Asm::s(Asm::T(0)), Asm::s(Asm::S(0)) }); p.mov(Asm::d(Asm::oC(0)), Asm::s(Asm::R(0))); p.end(); Asm q(D3DPS_VERSION(2, 0)); q.mov(Asm::d(Asm::oC(0)), Asm::s(Asm::C(0))); q.end();
    RasterStates r; r.TCIMapping = ShaderConv::TCIMASK_PASSTHRU; r.FillMode = D3DFILL_SOLID; r.ShadeMode = D3DSHADE_GOURAUD; r.PrimitiveType = D3DPT_TRIANGLELIST; r.AlphaFunc = D3DCMP_ALWAYS; std::vector<D3DVERTEXELEMENT9> e; D3DVERTEXELEMENT9 a = { 0, 0, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_POSITION, 0 }, b = { 0, 16, D3DDECLTYPE_FLOAT2, 0, D3DDECLUSAGE_TEXCOORD, 0 }; e.push_back(a); e.push_back(b); static const UINT f[16] = { 1 };
    VVar *vv = make_vs(&v.c, e, r, f); if (!vv->ok) return false; PVar *c = make_ps(p.c, r, vv->out), *k = make_ps(q.c, r, vv->out); quad.vs = vv->vs; quad.il = vv->il; quad.copy = c->ps; quad.colour = k->ps; return c->ok && k->ok;
}
struct RectF { float x0, y0, x1, y1; };
/* w, h: size of the target; r: where in it; t: which part of the texture (0..1); srv NULL: one colour */
static bool quad_draw(ID3D11RenderTargetView *to, ID3D11DepthStencilView *dv, unsigned w, unsigned h, RectF r, RectF t, ID3D11ShaderResourceView *srv, bool linear, const float *colour, float z, ID3D11DepthStencilState *ds, UINT ref, const D3D11_RECT *clip)
{
    if (!quad_make() || !w || !h) return false; float x0 = r.x0 * 2 / w - 1, x1 = r.x1 * 2 / w - 1, y0 = 1 - r.y0 * 2 / h, y1 = 1 - r.y1 * 2 / h; float v[4][6] = { { x0, y0, z, 1, t.x0, t.y0 }, { x1, y0, z, 1, t.x1, t.y0 }, { x0, y1, z, 1, t.x0, t.y1 }, { x1, y1, z, 1, t.x1, t.y1 } };
    unsigned off; UINT stride = 24; ID3D11Buffer *b = up_room(quad.vb, quad.size, quad.at, sizeof v, 24, D3D11_BIND_VERTEX_BUFFER, v, &off); if (!b) return false; float zero[256 / 4] = {}; ID3D11Buffer *x = quad.x.put(zero, sizeof zero); static const BlendKey bk = { 0, 2, 1, 1, 2, 1, 1, 0, { 15, 15, 15, 15 } }; static const DepthKey dk = { 0, 0, 8, 0, 1, 1, 1, 8, 0, 0, 0, 1, 1, 1, 8, 0 }; RastKey rk; memset(&rk, 0, sizeof rk); rk.fill = 3; rk.cull = 1; rk.scissor = clip != NULL; rk.ms = 1;
    ID3D11ShaderResourceView *none = NULL; ctx->PSSetShaderResources(0, 1, &none); ctx->OMSetRenderTargets(to ? 1 : 0, &to, dv); D3D11_VIEWPORT vp = { 0, 0, (float)w, (float)h, 0, 1 }; ctx->RSSetViewports(1, &vp); if (clip) ctx->RSSetScissorRects(1, clip); ctx->RSSetState(rast_state(rk)); ctx->OMSetBlendState(blend_state(bk), NULL, ~0u); ctx->OMSetDepthStencilState(ds ? ds : depth_state(dk), ref);
    ctx->IASetInputLayout(quad.il); ctx->IASetVertexBuffers(0, 1, &b, &stride, &off); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); ctx->VSSetShader(quad.vs, NULL, 0); ctx->VSSetConstantBuffers(3, 1, &x); ctx->GSSetShader(NULL, NULL, 0); ctx->PSSetConstantBuffers(3, 1, &x);
    if (srv) { SampKey k; memset(&k, 0, sizeof k); k.u = k.v = k.w = 3; k.mag = k.min = linear ? 2 : 1; k.aniso = 1; ID3D11SamplerState *s = samp_state(k); ctx->PSSetSamplers(0, 1, &s); ctx->PSSetShaderResources(0, 1, &srv); ctx->PSSetShader(quad.copy, NULL, 0); } else { float c[4] = {}; if (colour) memcpy(c, colour, 16); ID3D11Buffer *q = quad.c.put(c, 16); ctx->PSSetConstantBuffers(0, 1, &q); ctx->PSSetShader(quad.colour, NULL, 0); }
    ctx->Draw(4, 0); ctx->PSSetShaderResources(0, 1, &none); ctx->OMSetRenderTargets(0, NULL, NULL); return true;
}
#define AFTER_QUAD(d) ((d).dirty = D_ALL, (d).dirty_tex = (d).dirty_samp = 0xfffff, (d).vkey.clear(), (d).pkey.clear(), (d).vv = NULL, (d).pv = NULL, (d).gv = NULL)
static void colour_of(DWORD c, float *f) { f[0] = (c >> 16 & 255) / 255.f; f[1] = (c >> 8 & 255) / 255.f; f[2] = (c & 255) / 255.f; f[3] = (c >> 24) / 255.f; }

void Device9::clear(const uint32_t *p, unsigned n)
{
    DWORD flags = p[0]; float c[4], z = fl(p[2]); colour_of(p[1], c); unsigned rects = n > 4 ? (n - 4) / 4 : 0; const LONG *r = (const LONG *)(p + 4); if (dirty & D_RT) targets(); bool srgb = rs[D3DRS_SRGBWRITEENABLE] & 1; if (z < 0) z = 0; if (z > 1) z = 1;
    LONG x0 = vp.X, y0 = vp.Y, x1 = vp.X + vp.Width, y1 = vp.Y + vp.Height; if (rs[D3DRS_SCISSORTESTENABLE]) { x0 = max(x0, sc.left); y0 = max(y0, sc.top); x1 = min(x1, sc.right); y1 = min(y1, sc.bottom); }
    /* The viewport, the scissors and the rectangles cut it, and each surface its own size. True: that is all of it */
    std::vector<D3D11_RECT> l; auto parts = [&](LONG W, LONG H) {
        l.clear(); LONG a = min(x1, W), b = min(y1, H); for (unsigned i = 0; i < (rects ? rects : 1); i++) { D3D11_RECT q = { x0, y0, a, b }; if (rects) { q.left = max(r[i * 4], x0); q.top = max(r[i * 4 + 1], y0); q.right = min(r[i * 4 + 2], a); q.bottom = min(r[i * 4 + 3], b); } if (q.left < q.right && q.top < q.bottom) l.push_back(q); }
        for (auto &q : l) if (q.left <= 0 && q.top <= 0 && q.right >= W && q.bottom >= H) return true; return false;
    };
    if (flags & D3DCLEAR_TARGET) for (int i = 0; i < 4; i++) if (rt[i]) {
        ID3D11RenderTargetView *v = twins ? tw[i].big->target(0, srgb) : rt[i]->target(rt_part[i], srgb); if (!v) continue; unsigned w = rt[i]->lw(rt_part[i]), h = rt[i]->lh(rt_part[i]); bool all = parts(w, h); if (l.empty()) continue; rt[i]->flat_old = true; if (!(rt_part[i] & 15)) rt[i]->old_mips = true;
        if (all) ctx->ClearRenderTargetView(v, c); else if (ctx1) ctx1->ClearView(v, c, l.data(), l.size()); else { if (twins) { w = tw[i].big->w; h = tw[i].big->h; } for (auto &q : l) { RectF a = { (float)q.left, (float)q.top, (float)q.right, (float)q.bottom }, t = {}; quad_draw(v, NULL, w, h, a, t, NULL, false, c, 0, NULL, 0, NULL); } AFTER_QUAD(*this); }
    }
    if ((flags & (D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL)) && ds) {
        Tex *first = NULL, *t = ds; unsigned part = ds_part; if (small_ds) { unsigned fp = 0; for (int i = 0; i < 4 && !first; i++) if (rt[i]) { first = rt[i]; fp = rt_part[i]; } if (!first) return; t = substitute(first, fp); part = 0; }
        ID3D11DepthStencilView *v = t ? t->depth(part) : NULL; if (!v) return; LONG W = t->lw(part), H = t->lh(part);
        if (parts(W, H)) ctx->ClearDepthStencilView(v, (flags & D3DCLEAR_ZBUFFER ? D3D11_CLEAR_DEPTH : 0) | (flags & D3DCLEAR_STENCIL ? D3D11_CLEAR_STENCIL : 0), z, p[3]);
        else if (!l.empty()) { DepthKey k; memset(&k, 0, sizeof k); k.z = k.write = (flags & D3DCLEAR_ZBUFFER) != 0; k.func = 8; k.st = (flags & D3DCLEAR_STENCIL) != 0; k.fail = k.zfail = k.pass = k.cfail = k.czfail = k.cpass = 3; k.sfunc = k.cfunc = 8; k.mask = k.wmask = 255; for (auto &q : l) { RectF a = { (float)q.left, (float)q.top, (float)q.right, (float)q.bottom }, n0 = {}; quad_draw(NULL, v, W, H, a, n0, NULL, false, NULL, z, depth_state(k), p[3] & 255, NULL); } AFTER_QUAD(*this); }
    }
}
/* One level or side of a texture, to read from */
static ID3D11ShaderResourceView *part_view(Tex *t, unsigned part)
{
    if (!t->res) return NULL; t->use_for_reading(); if (t->levels == 1 && t->faces == 1) { ID3D11ShaderResourceView *v = t->view(false); if (v) v->AddRef(); return v; } D3D11_SHADER_RESOURCE_VIEW_DESC d; memset(&d, 0, sizeof d); d.Format = t->f->view; ID3D11ShaderResourceView *v = NULL;
    if (t->faces > 1) { d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY; d.Texture2DArray.MostDetailedMip = part & 15; d.Texture2DArray.MipLevels = 1; d.Texture2DArray.FirstArraySlice = part >> 4; d.Texture2DArray.ArraySize = 1; } else { d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; d.Texture2D.MostDetailedMip = part & 15; d.Texture2D.MipLevels = 1; }
    dev->CreateShaderResourceView(t->samples > 1 ? t->flat : t->res, &d, &v); return v;
}
void Device9::stretch(const uint32_t *p)
{
    Tex *s = (Tex *)get(p[0], T_TEX), *d = (Tex *)get(p[6], T_TEX); if (!s || !d || !s->res || !d->res) return; settle(s); settle(d); unsigned sp = p[1], dp = p[7]; RECT a, b; memcpy(&a, p + 2, 16); memcpy(&b, p + 8, 16); bool same = a.right - a.left == b.right - b.left && a.bottom - a.top == b.bottom - b.top; if (dp & 15) ; else d->old_mips = true;
    if (s->f->depth || d->f->depth) { if (s->f->res == d->f->res && s->w == d->w && s->h == d->h && s->samples == d->samples) { ctx->OMSetRenderTargets(0, NULL, NULL); dirty |= D_RT; ctx->CopyResource(d->res, s->res); } return; }
    if (same && s->f->res == d->f->res && d->samples == 1 && a.left >= 0 && a.top >= 0 && a.right <= (LONG)s->lw(sp) && a.bottom <= (LONG)s->lh(sp) && s != d) { s->use_for_reading(); D3D11_BOX x = { (UINT)a.left, (UINT)a.top, 0, (UINT)a.right, (UINT)a.bottom, 1 }; if (s->f->block == 4) { x.right = (x.right + 3) & ~3; x.bottom = (x.bottom + 3) & ~3; } ctx->CopySubresourceRegion(d->res, d->sub(dp), b.left, b.top, 0, s->samples > 1 ? s->flat : s->res, s->sub(sp), &x); d->flat_old = true; return; }
    ID3D11RenderTargetView *t = d->target(dp, false); ID3D11ShaderResourceView *v = part_view(s, sp); if (t && v) { float w = s->lw(sp), h = s->lh(sp); RectF to = { (float)b.left, (float)b.top, (float)b.right, (float)b.bottom }, from = { a.left / w, a.top / h, a.right / w, a.bottom / h }; quad_draw(t, NULL, d->lw(dp), d->lh(dp), to, from, v, p[12] >= D3DTEXF_LINEAR, NULL, 0, NULL, 0, NULL); AFTER_QUAD(*this); d->flat_old = true; } if (v) v->Release();
}
void Device9::fill(const uint32_t *p)
{
    Tex *t = (Tex *)get(p[0], T_TEX); if (!t) return; settle(t); ID3D11RenderTargetView *v = t->target(p[1], false); if (!v) return; float c[4]; colour_of(p[6], c); D3D11_RECT r; memcpy(&r, p + 2, 16); t->flat_old = true; if (!(p[1] & 15)) t->old_mips = true;
    if (r.left <= 0 && r.top <= 0 && r.right >= (LONG)t->lw(p[1]) && r.bottom >= (LONG)t->lh(p[1])) ctx->ClearRenderTargetView(v, c); else if (ctx1) ctx1->ClearView(v, c, &r, 1);
}

/* ---- Data ---- */
/* What is handed over takes memory a second time until the graphics card has got it: a game that loads a new area needed some hundred MB more for that, and the
   libraries kept them.  So after each part of this size the card must have reached the end of the part before. */
#define PART_ON_THE_WAY (12u << 20)
static struct { ID3D11Query *q[2]; unsigned at; size_t sum; bool used[2]; } way;
static void on_the_way(size_t n)
{
    way.sum += n; if (way.sum < PART_ON_THE_WAY) return; way.sum = 0; D3D11_QUERY_DESC d = { D3D11_QUERY_EVENT, 0 }; ID3D11Query *&now = way.q[way.at], *&old = way.q[way.at ^ 1]; if (!now && FAILED(dev->CreateQuery(&d, &now))) { now = NULL; return; }
    ctx->End(now); ctx->Flush(); way.used[way.at] = true;
    if (way.used[way.at ^ 1]) { BOOL done = FALSE; LONGLONG start = now_ms(); unsigned k = 0; while (ctx->GetData(old, &done, sizeof done, 0) == S_FALSE && now_ms() - start < 1000) { if (++k < 50) SwitchToThread(); else Sleep(1); } counts.way_ms += (uint32_t)(now_ms() - start); counts.way++; }
    way.at ^= 1;
}
void Device9::put_texture(const uint32_t *p, const uint8_t *data, size_t have)
{
    Tex *t = (Tex *)get(p[0], T_TEX); if (!t || !t->res) return; settle(t); unsigned part = p[1], x = p[2], y = p[3], z = p[4], w = p[5], h = p[6], d = p[7], row = p[8], bl = t->f->block; if ((part & 15) >= t->levels || (part >> 4) >= t->faces || !w || !h || !d || t->samples > 1) return; unsigned lw = t->lw(part), lh = t->lh(part), ld = t->ld(part); if (x + w > lw || y + h > lh || z + d > ld || x % bl || y % bl) return;
    unsigned n = (w + bl - 1) / bl, rows = (h + bl - 1) / bl; if (row < n * t->f->bytes || (size_t)row * rows * d > have) return; UINT pitch = row; std::vector<uint8_t> tmp; if (t->f->conv) { pitch = n * t->f->out; tmp.resize((size_t)pitch * rows * d); for (unsigned i = 0; i < rows * d; i++) line_in(t->f->conv, data + i * row, &tmp[i * pitch], n); data = tmp.data(); }
    D3D11_BOX b = { x, y, z, x + w, y + h, z + d }; if (bl == 4) { b.right = (b.right + 3) & ~3; b.bottom = (b.bottom + 3) & ~3; } bool all = !x && !y && !z && w == lw && h == lh && d == ld; ctx->UpdateSubresource(t->res, t->sub(part), all ? NULL : &b, data, pitch, pitch * rows); if (!(part & 15)) t->old_mips = true; on_the_way((size_t)pitch * rows * d);
}
void Device9::put_buffer(const uint32_t *p, const uint8_t *data, size_t have)
{
    Buf *b = (Buf *)get(p[0], T_BUF); unsigned off = p[1], n = p[2], how = p[3]; if (!b || n > have || off > b->size || n > b->size - off || !n) return; if (b->isize) memcpy(b->copy.data() + off, data, n); if (!b->b) return;
    size_t taken = n; if (b->dynamic) { D3D11_MAPPED_SUBRESOURCE m; bool whole = how == 1 || b->fresh; if (SUCCEEDED(ctx->Map(b->b, 0, whole ? D3D11_MAP_WRITE_DISCARD : D3D11_MAP_WRITE_NO_OVERWRITE, 0, &m))) { memcpy((char *)m.pData + off, data, n); ctx->Unmap(b->b, 0); b->fresh = false; if (whole) taken = b->size; } }
    else { if (b->old && n != b->size) { b->clear(); taken += b->size; } b->old = false; D3D11_BOX x = { b->at + off, 0, 0, b->at + off + n, 1, 1 }; ctx->UpdateSubresource(b->b, 0, !b->in && n == b->size ? NULL : &x, data, n, n); } on_the_way(taken);
}

/* ---- Answers ---- */
struct Answer { std::vector<uint8_t> d; uint32_t row = 0, lines = 0; }; static CRITICAL_SECTION lock_; static CONDITION_VARIABLE wake_; static std::map<uint64_t, Answer> answers; static std::map<uint64_t, uint64_t> numbers; static std::map<uint32_t, uint32_t> waiting_pictures, waiting_blocks; static uint64_t waiting_bytes; static uint64_t bytes_of(const X3DBlock *b) { return b->words * 4ull + b->data_size; } struct Asked { uint64_t key; ID3D11Query *q; D3DQUERYTYPE t; }; static std::deque<Asked> asked;
struct Guard { Guard() { EnterCriticalSection(&lock_); } ~Guard() { LeaveCriticalSection(&lock_); } };
static uint64_t key_of(uint32_t dev_, uint32_t id) { return (uint64_t)dev_ << 32 | id; }
void Device9::read(const uint32_t *p)
{
    Tex *t = (Tex *)get(p[0], T_TEX); unsigned part = p[1], x = p[2], y = p[3], z = p[4], w = p[5], h = p[6], d = p[7]; Answer a; if (t) settle(t); if (t && t->res && w && h && d && x + w <= t->lw(part) && y + h <= t->lh(part)) {
        t->use_for_reading(); unsigned bl = t->f->block, n = (w + bl - 1) / bl, rows = (h + bl - 1) / bl; a.row = n * t->f->bytes; a.lines = rows * d; a.d.resize((size_t)a.row * a.lines); D3D11_TEXTURE2D_DESC s = { (n * bl), (rows * bl), 1, 1, t->f->res, { 1, 0 }, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ }; ID3D11Texture2D *st_ = NULL; D3D11_MAPPED_SUBRESOURCE m;
        if (t->kind != 2 && SUCCEEDED(dev->CreateTexture2D(&s, NULL, &st_))) { D3D11_BOX b = { x, y, 0, x + w, y + h, 1 }; if (bl == 4) { b.right = (b.right + 3) & ~3; b.bottom = (b.bottom + 3) & ~3; } bool whole = t->f->depth != 0; ctx->CopySubresourceRegion(st_, 0, 0, 0, 0, t->samples > 1 ? t->flat : t->res, t->sub(part), whole ? NULL : &b); if (SUCCEEDED(ctx->Map(st_, 0, D3D11_MAP_READ, 0, &m))) { for (unsigned i = 0; i < rows; i++) { const uint8_t *q = (const uint8_t *)m.pData + i * m.RowPitch; if (t->f->conv) line_out(t->f->conv, q, &a.d[i * a.row], n); else memcpy(&a.d[i * a.row], q, a.row); } ctx->Unmap(st_, 0); } st_->Release(); }
    }
    Guard g; answers[key_of(id, p[8])] = std::move(a);
}
static void poll()      /* questions that the graphics card has answered meanwhile */
{
    while (!asked.empty()) { Asked &a = asked.front(); UINT64 v = 0; HRESULT hr = ctx->GetData(a.q, &v, a.t == D3DQUERYTYPE_EVENT ? sizeof(BOOL) : 8, 0); if (hr == S_FALSE) break; if (a.t == D3DQUERYTYPE_EVENT || FAILED(hr)) v = 1; if (a.t == D3DQUERYTYPE_OCCLUSION && v > 0xffffffff) v = 0xffffffff; { Guard g; numbers[a.key] = v; } a.q->Release(); asked.pop_front(); }
}
static ID3D11Query *new_query(D3D11_QUERY t) { D3D11_QUERY_DESC d = { t, 0 }; ID3D11Query *q = NULL; dev->CreateQuery(&d, &q); return q; }

/* ---- The picture for the screen ----
   Everything is drawn with one device, in order, so a picture can be shown as soon as its commands are given. Each device has three
   textures for finished pictures: one is on the screen, two may wait for their time (vertical sync of the program). */
struct Out { X3DPicture p; bool on; }; static std::map<uint32_t, Out> outs; static uint32_t picture_serial = 1; static volatile bool news;
static void shown_free(Shown &s) { for (int i = 0; i < 3; i++) { drop(s.v[i]); drop(s.t[i]); } }
bool Device9::arrive(double now)       /* pictures whose time has come */
{
    bool any = false; while (!coming.empty() && coming.front().due <= now + 0.3) { Coming &c = coming.front(); { Guard g; Out &o = outs[id]; o.p = c.p; o.on = c.on; waiting_pictures[id]--; } coming.pop_front(); any = true; } if (any) news = true; return any;
}
void Device9::present(const uint32_t *p)
{
    Tex *b = (Tex *)get(p[0], T_TEX); Coming c; memset(&c, 0, sizeof c); static uint32_t pictures; double now = now_ms(), step = p[10] * 1000.0 / 60;
    if (b) settle(b); if (b && b->res && (p[9] & X3D_SHOWN)) {
        Shown &s = shown; if (s.w != b->w || s.hh != b->h) {
            arrive(1e300); { Guard g; outs.erase(id); } shown_free(s); s.w = b->w; s.hh = b->h; s.serial = picture_serial++; D3D11_TEXTURE2D_DESC t = { b->w, b->h, 1, 1, F_(B8G8R8A8_UNORM), { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, 0, 0 };
            for (int i = 0; i < 3; i++) if (SUCCEEDED(dev->CreateTexture2D(&t, NULL, &s.t[i]))) dev->CreateRenderTargetView(s.t[i], NULL, &s.v[i]);
        }
        int i = s.next; s.next = (i + 1) % 3; b->use_for_reading(); ID3D11ShaderResourceView *v = b->view(false); if (s.v[i] && v) { RectF a = { 0, 0, (float)s.w, (float)s.hh }, t = { 0, 0, 1, 1 }; quad_draw(s.v[i], NULL, s.w, s.hh, a, t, v, false, NULL, 0, NULL, 0, NULL); AFTER_QUAD(*this); c.on = true; }
        c.p.texture = s.t[i]; c.p.serial = s.serial * 4 + i; c.p.picture = ++pictures; c.p.w = s.w; c.p.h = s.hh; const int *q = (const int *)p; c.p.u0 = (float)q[1] / s.w; c.p.v0 = (float)q[2] / s.hh; c.p.u1 = (float)q[3] / s.w; c.p.v1 = (float)q[4] / s.hh; c.p.x0 = q[5]; c.p.y0 = q[6]; c.p.x1 = q[7]; c.p.y1 = q[8]; c.p.full = (p[9] & X3D_FULL) != 0; c.p.key = p[11];
    }
    c.due = step > 0 && last_due + step > now ? last_due + step : now; if (c.due - now > 100) c.due = now; last_due = c.due; coming.push_back(c); arrive(now);
}
Device9::~Device9()
{
    if (shown.serial) say("a program has ended, there were %u textures with %d MB, %u buffers with %d MB, %u programs", counts.textures, (int)(counts.texture_bytes >> 20), counts.buffers, (int)(counts.buffer_bytes >> 20), (unsigned)(all_vs.size() + all_ps.size() + all_gs.size()));
    coming.clear(); { Guard g; outs.erase(id); } news = true; shown_free(shown); for (auto t : things) delete t; for (auto &o : other_ds) delete o.second; for (auto &o : bigs) delete o.second; drop(up_vb); drop(up_ib); ctx->ClearState(); ctx->Flush(); for (auto &q : open_queries) if (q.second) q.second->Release();
    for (CBuf *b : { &cvf, &cvi, &cvb, &cvx, &cpf, &cpi, &cpb, &cpx, &cpx2 }) drop(b->b);
}

/* ---- The stream ---- */
/* What takes the time in this piece, see X3DCounts.parts */
static float parts[X3D_PARTS];
static int part_of(unsigned op)
{
    switch (op) {
    case X3D_C_DRAW: case X3D_C_DRAW_INDEXED: case X3D_C_DRAW_UP: return 1;
    case X3D_C_NEW_SHADER: return 2;
    case X3D_C_NEW_TEXTURE: case X3D_C_NEW_BUFFER: return 3;
    case X3D_C_PUT_TEXTURE: case X3D_C_PUT_BUFFER: case X3D_C_MIPS: return 4;
    case X3D_C_STRETCH: case X3D_C_FILL: case X3D_C_READ: case X3D_C_PRESENT: case X3D_C_CLEAR: return 5;
    default: return 0;
    }
}
struct Part { int k = 0; double t; unsigned made; void end() { if (k) parts[(k == 1 && made != programs_made ? 2 : k) - 1] += (float)(now_ms() - t); k = 0; } ~Part() { end(); } void begin(unsigned op) { if (k) end(); if ((k = part_of(op))) { t = now_ms(); made = programs_made; } } };
bool Device9::run(const uint32_t *p, unsigned words, const uint8_t *data, size_t data_size)
{
    const uint32_t *end = p + words; Part part; memset(parts, 0, sizeof parts);
    while (p < end) {
        unsigned op = *p & 255, n = *p >> 8; p++; const uint8_t *d = NULL; size_t dn = 0; bool far_ = n == X3D_FAR; if (far_) { if (p >= end) break; n = *p++; d = data; dn = data_size; } if (n > (size_t)(end - p)) { ONCE("the stream is broken: command %u, %u words, %d left of %u, before: %08x %08x %08x %08x", op, n, (int)(end - p), words, p[-2], p[-3], p[-4], p[-5]); break; } const uint32_t *q = p; p += n;
#define NEED(k) if (n < (k)) continue; if (!far_) { d = (const uint8_t *)(q + (k)); dn = (n - (k)) * 4; }
        part.begin(op);
        switch (op) {
        case X3D_C_RS: NEED(2) set_rs(q[0], q[1]); break;
        case X3D_C_SS: NEED(3) if (q[0] < 20 && q[1] < 14) { ss[q[0]][q[1]] = q[2]; dirty_samp |= 1u << q[0]; if (q[1] == D3DSAMP_SRGBTEXTURE) dirty_tex |= 1u << q[0]; } break;
        case X3D_C_TSS: NEED(3) if (q[0] < 8 && q[1] < 33) { tss[q[0]][q[1]] = q[2]; unsigned t = q[1]; if (t == D3DTSS_CONSTANT) dirty |= D_PF; else if ((t >= D3DTSS_BUMPENVMAT00 && t <= D3DTSS_BUMPENVMAT11) || t == D3DTSS_BUMPENVLSCALE || t == D3DTSS_BUMPENVLOFFSET) dirty |= D_PF | D_PX2; else dirty |= D_VS | D_PS | D_FIX; } break;
        case X3D_C_TEXTURE: NEED(2) if (q[0] < 20) { Tex *o = tex[q[0]], *t = (Tex *)get(q[1], T_TEX); tex[q[0]] = t; dirty_tex |= 1u << q[0]; if (ds && (o == ds) != (t == ds)) dirty |= D_RT; if ((o ? o->lod : 0) != (t ? t->lod : 0)) dirty_samp |= 1u << q[0]; if (!o != !t || (o && t && (o->kind != t->kind || o->shadow != t->shadow || o->f->swz != t->f->swz))) { dirty |= D_PS; dirty_samp |= 1u << q[0]; if (q[0] > 15) dirty |= D_VS; } } break;
        case X3D_C_STREAM: NEED(4) if (q[0] < 16) { auto &s = st[q[0]]; s.b = (Buf *)get(q[1], T_BUF); s.offset = q[2]; s.stride = q[3]; dirty |= D_VB; } break;
        case X3D_C_FREQ: NEED(2) if (q[0] < 16) { st[q[0]].freq = q[1]; dirty |= D_VS; } break;
        case X3D_C_INDICES: NEED(1) ib = (Buf *)get(q[0], T_BUF); if (ib && !ib->isize) ib = NULL; dirty |= D_IB; break;
        case X3D_C_DECL: { NEED(1) uint32_t o = decl ? decl->serial : 0; decl = (Decl *)get(q[0], T_DECL); if (o != (decl ? decl->serial : 0)) dirty |= D_VS; break; }
        case X3D_C_VS: NEED(1) vs = (Program *)get(q[0], T_PROG); if (vs && vs->pixel) vs = NULL; dirty |= D_VS | D_VF | D_VX | D_FIX; break;
        case X3D_C_PS: { NEED(1) Program *o = ps; ps = (Program *)get(q[0], T_PROG); if (ps && !ps->pixel) ps = NULL; dirty |= D_PS | D_PF; if (!o != !ps && !vs) dirty |= D_VS; break; }
        case X3D_C_VSF: NEED(1) if (q[0] < 256) { unsigned k = (n - 1) * 4; if (k > (256 - q[0]) * 16) k = (256 - q[0]) * 16; memcpy(vsf[q[0]], q + 1, k); dirty |= vs ? D_VF : 0; } break;
        case X3D_C_PSF: NEED(1) if (q[0] < 224) { unsigned k = (n - 1) * 4; if (k > (224 - q[0]) * 16) k = (224 - q[0]) * 16; memcpy(psf[q[0]], q + 1, k); dirty |= ps ? D_PF : 0; } break;
        case X3D_C_VSI: NEED(1) if (q[0] < 16) { memcpy(vsi[q[0]], q + 1, min((n - 1) * 4, (16 - q[0]) * 16)); dirty |= D_VI; } break; case X3D_C_PSI: NEED(1) if (q[0] < 16) { memcpy(psi[q[0]], q + 1, min((n - 1) * 4, (16 - q[0]) * 16)); dirty |= D_PI; } break;
        case X3D_C_VSB: NEED(1) if (q[0] < 16) { memcpy(vsb + q[0], q + 1, min((n - 1) * 4, (16 - q[0]) * 4)); dirty |= D_VBO; } break; case X3D_C_PSB: NEED(1) if (q[0] < 16) { memcpy(psb + q[0], q + 1, min((n - 1) * 4, (16 - q[0]) * 4)); dirty |= D_PB; } break;
        case X3D_C_TRANSFORM: NEED(17) if (q[0] < 266) { memcpy(&tr[q[0]], q + 1, 64); dirty |= D_FIX; if (q[0] < 2) dirty |= D_VX; if (q[0] == 1 && rs[D3DRS_FOGENABLE]) dirty |= D_PS; } break;
        case X3D_C_LIGHT: NEED(1 + sizeof(D3DLIGHT9) / 4) { LightAt &l = lights[q[0]]; if (l.on && ((const D3DLIGHT9 *)(q + 1))->Type != l.l.Type) dirty |= D_VS; memcpy(&l.l, q + 1, sizeof l.l); dirty |= D_FIX; } break;
        case X3D_C_LIGHT_ON: NEED(2) lights[q[0]].on = q[1]; dirty |= D_VS | D_FIX; break;
        case X3D_C_MATERIAL: NEED(sizeof(D3DMATERIAL9) / 4) memcpy(&mat, q, sizeof mat); dirty |= D_FIX; break;
        case X3D_C_CLIP: NEED(5) if (q[0] < 6) { memcpy(clip[q[0]], q + 1, 16); dirty |= D_VX; } break;
        case X3D_C_VIEWPORT: NEED(6) memcpy(&vp, q, 24); dirty |= D_VP | D_VX | D_FIX; break;
        case X3D_C_SCISSOR: NEED(4) memcpy(&sc, q, 16); dirty |= D_SC; break;
        case X3D_C_RT: NEED(3) if (q[0] < 4) { Tex *t = (Tex *)get(q[1], T_TEX); if (t && ((q[2] & 15) >= t->levels || q[2] >> 4 >= t->faces)) t = NULL; rt[q[0]] = t; rt_part[q[0]] = q[2]; dirty |= D_RT; } break;
        case X3D_C_DS: { NEED(2) Tex *t = (Tex *)get(q[0], T_TEX); if (t && ((q[1] & 15) >= t->levels || q[1] >> 4 >= t->faces)) t = NULL; ds = t; ds_part = q[1]; dirty |= D_RT; break; }
        case X3D_C_CLEAR: NEED(4) clear(q, n); break;
        case X3D_C_DRAW: NEED(3) counts.draws++; draw(q[0], q[1], q[2]); break;
        case X3D_C_DRAW_INDEXED: NEED(6) counts.draws++; draw_indexed(q); break;
        case X3D_C_DRAW_UP: NEED(7) counts.draws++; draw_up(q, d, dn); break;
        case X3D_C_NEW_TEXTURE: { NEED(9) Tex *t = new Tex; t->kind = q[1]; t->w = q[2]; t->h = q[3]; t->d = q[4]; t->levels = q[5]; t->usage = q[6]; t->f = format_of(q[7]); t->samples = q[8] >= 2 && q[8] <= 16 ? q[8] : 1; t->faces = t->kind == 1 ? 6 : 1; t->autogen = q[6] & D3DUSAGE_AUTOGENMIPMAP; if (!t->f || t->levels > 15 || !t->levels || t->w > 16384 || t->h > 16384 || t->d > 2048) { delete t; break; } add(q[0], t); t->make(); break; }
        case X3D_C_NEW_BUFFER: { NEED(5) if (q[2] > 1u << 28) break; Buf *b = new Buf; b->size = (q[2] + 3) & ~3; b->isize = q[1] ? q[4] : 0; b->dynamic = q[3] & D3DUSAGE_DYNAMIC; if (b->isize) b->copy.resize(b->size); D3D11_BUFFER_DESC x = { b->size, b->dynamic ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_DEFAULT, q[1] ? (UINT)D3D11_BIND_INDEX_BUFFER : (UINT)D3D11_BIND_VERTEX_BUFFER, b->dynamic ? (UINT)D3D11_CPU_ACCESS_WRITE : 0 }; HRESULT hr = S_OK; if (!b->share()) { hr = room(b->size) ? dev->CreateBuffer(&x, NULL, &b->b) : E_OUTOFMEMORY; if (SUCCEEDED(hr)) counts.buffers_real++; } if (FAILED(hr)) ONCE("no buffer of %u bytes: 0x%lx", b->size, (unsigned long)hr); else { counts.buffers++; counts.buffer_bytes += b->size; } add(q[0], b); break; }
        case X3D_C_NEW_DECL: { NEED(1) Decl *x = new Decl; for (unsigned i = 0; i + 2 < n + 1 && i / 2 < 64; i += 2) { D3DVERTEXELEMENT9 e; memcpy(&e, q + 1 + i, 8); if (e.Stream > 15) continue; if (e.Usage == D3DDECLUSAGE_POSITIONT && !e.UsageIndex) x->flat = true; x->e.push_back(e); } x->serial = serial_of('l', x->e.data(), x->e.size() * sizeof(D3DVERTEXELEMENT9)); add(q[0], x); break; }
        case X3D_C_NEW_SHADER: { NEED(3) if (q[2] > dn / 4 || q[2] < 2) break; Program *x = new Program; x->pixel = q[1]; x->code.assign((const DWORD *)d, (const DWORD *)d + q[2]); x->serial = serial_of(q[1] ? 'p' : 'v', d, q[2] * 4); add(q[0], x); break; }
        case X3D_C_NEW_QUERY: { NEED(2) Question *x = new Question; x->t = (D3DQUERYTYPE)q[1]; add(q[0], x); break; }
        case X3D_C_FREE: NEED(1) forget(q[0]); break;
        case X3D_C_LOD: { NEED(2) Tex *t = (Tex *)get(q[0], T_TEX); if (t) { t->lod = q[1]; for (int i = 0; i < 20; i++) if (tex[i] == t) dirty_samp |= 1u << i; } break; }
        case X3D_C_PUT_TEXTURE: NEED(9) put_texture(q, d, dn); break;
        case X3D_C_PUT_BUFFER: NEED(4) put_buffer(q, d, dn); break;
        case X3D_C_STRETCH: NEED(13) stretch(q); break;
        case X3D_C_FILL: NEED(7) fill(q); break;
        case X3D_C_MIPS: { NEED(1) Tex *t = (Tex *)get(q[0], T_TEX); if (t) { settle(t); t->old_mips = true; } for (int i = 0; i < 20; i++) if (t && tex[i] == t) dirty_tex |= 1u << i; break; }
        case X3D_C_QUERY_BEGIN: { NEED(1) Question *x = (Question *)get(q[0], T_QUERY); if (x && x->t == D3DQUERYTYPE_OCCLUSION) { drop(x->q); x->q = new_query(D3D11_QUERY_OCCLUSION); if (x->q) ctx->Begin(x->q); } break; }
        case X3D_C_QUERY_END: {
            NEED(2) Question *x = (Question *)get(q[0], T_QUERY); if (!x) break; Asked a = { key_of(id, q[1]), NULL, x->t }; if (x->t == D3DQUERYTYPE_OCCLUSION) { a.q = x->q; x->q = NULL; } else if (x->t == D3DQUERYTYPE_EVENT) a.q = new_query(D3D11_QUERY_EVENT);
            if (a.q) { ctx->End(a.q); asked.push_back(a); } else { LARGE_INTEGER c; QueryPerformanceCounter(&c); Guard g; numbers[a.key] = x->t == D3DQUERYTYPE_TIMESTAMP ? c.QuadPart : x->t == D3DQUERYTYPE_TIMESTAMPFREQ ? qpf.QuadPart : 0; } break; }
        case X3D_C_PRESENT: NEED(12) counts.pictures++; present(q); break;
        case X3D_C_READ: NEED(9) counts.reads++; read(q); break;
        case X3D_C_RESET: untwin(); tw_ds = NULL; reset(); memset(rt, 0, sizeof rt); ds = NULL; break;
        case X3D_C_END: return true;
        }
    }
    return false;
}

/* ---------- The work: in the thread of the graphics library with its device, or (tests) in a thread and with a device of our own ---------- */
static X3DBlock *head, **tail = &head; static std::map<uint32_t, Device9 *> devices; static ID3DDeviceContextState *mine;
/* Draws what is there, but not much longer than this time. Returns after how many ms it wants to be called again, -1: when there is something new. */
static std::map<uint32_t, int64_t> last_call;                                       /* when each program called for the last time, by the clock of Linux */
static int work(double budget)
{
    double begin = now_ms(), now = begin; bool late = false;
    for (;;) {
        if (!asked.empty()) poll();
        for (auto &d : devices) d.second->arrive(now);
        X3DBlock *b; { Guard g; X3DBlock **q = &head; while (*q) { auto d = devices.find((*q)->device); if (d == devices.end() || !d->second->busy()) break; q = &(*q)->next; } b = *q; if (b && late) return 0; if (b) { *q = b->next; if (!b->next) tail = q; } }
        if (!b) break;
        Device9 *&d = devices[b->device]; if (!d) d = new Device9(b->device); double t = now_ms(); bool gone = d->run(b->stream, b->words, b->data, b->data_size); t = now_ms() - t; counts.pieces++; counts.bytes += b->words * 4ull + b->data_size; counts.ms += t; if (t > counts.longest) { counts.longest = t; memcpy(counts.parts, parts, sizeof parts); } complaints("after a block"); if (gone) { delete d; devices.erase(b->device); }
        { static bool lost; HRESULT hr; if (!lost && FAILED(hr = dev->GetDeviceRemovedReason())) { lost = true; say("THE GRAPHICS CARD IS GONE: 0x%lx. There were %u textures with %d MB, %u buffers with %d MB", (unsigned long)hr, counts.textures, (int)(counts.texture_bytes >> 20), counts.buffers, (int)(counts.buffer_bytes >> 20)); } }
        { Guard g; waiting_blocks[b->device]--; if (gone) { waiting_blocks.erase(b->device); waiting_pictures.erase(b->device); last_call.erase(b->device); } waiting_bytes -= bytes_of(b); } x3dh_drop(b); now = now_ms(); late = now - begin > budget;
    }
    double soon = asked.empty() ? 1e9 : 1; for (auto &d : devices) if (!d.second->coming.empty()) soon = min(soon, max(d.second->coming.front().due - now, 0.0)); if (!asked.empty()) ctx->Flush();
    return soon > 1e8 ? -1 : (int)ceil(soon);
}
static DWORD WINAPI worker(void *)
{
    for (;;) { int w = work(1e9); if (news) { news = false; if (x3dh_ready) x3dh_ready(); } EnterCriticalSection(&lock_); if (!head || w > 0) SleepConditionVariableCS(&wake_, &lock_, w < 0 ? INFINITE : w ? w : 1); LeaveCriticalSection(&lock_); }
}
extern "C" {
int x3dh_start(void *given)
{
    static int state; if (state) return state > 0; state = -1; QueryPerformanceFrequency(&qpf); static const D3D_FEATURE_LEVEL lv[] = { (D3D_FEATURE_LEVEL)0xb100, D3D_FEATURE_LEVEL_11_0 }; D3D_FEATURE_LEVEL got; HRESULT hr;
    if (given) {
        /* The graphics library remembers how it has set everything. So we get a set of our own, and it finds its own one again. */
        dev = (ID3D11Device *)given; dev->AddRef(); dev->GetImmediateContext(&ctx); got = dev->GetFeatureLevel(); ID3D11Device1 *d1 = NULL; ctx->QueryInterface(__uuidof(ID3D11DeviceContext1), (void **)&ctx1); dev->QueryInterface(__uuidof(ID3D11Device1), (void **)&d1);
        if (got < D3D_FEATURE_LEVEL_11_0 || !d1 || !ctx1) { say("the graphics card cannot do it: level %x, new kind of device: %s", got, d1 && ctx1 ? "yes" : "no"); return 0; }
        hr = d1->CreateDeviceContextState(dev->GetCreationFlags() & D3D11_CREATE_DEVICE_SINGLETHREADED ? D3D11_1_CREATE_DEVICE_CONTEXT_STATE_SINGLETHREADED : 0, &got, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device1), NULL, &mine); d1->Release();
        if (FAILED(hr) || !mine) { say("no state of our own: 0x%lx", (unsigned long)hr); return 0; }
        InitializeCriticalSection(&lock_); InitializeConditionVariable(&wake_); state = 1; say("ready, level %x", got); return 1;
    }
#ifdef X3D_OWN_DEVICE
    hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, lv, 2, D3D11_SDK_VERSION, &dev, &got, &ctx);
    if (hr == E_INVALIDARG) hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, lv + 1, 1, D3D11_SDK_VERSION, &dev, &got, &ctx);
#ifdef X3D_DEBUG       /* tests on a computer without a graphics card, with everything that Direct3D has to complain about */
    if (dev) { dev->Release(); dev = NULL; ctx->Release(); ctx = NULL; } for (int soft = 0; soft < 2 && !dev; soft++) for (int dbg = 1; dbg >= 0 && !dev; dbg--) { hr = D3D11CreateDevice(NULL, soft ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT | (dbg ? D3D11_CREATE_DEVICE_DEBUG : 0), lv, 2, D3D11_SDK_VERSION, &dev, &got, &ctx); say("device: soft %d, talking %d: 0x%lx", soft, dbg, (unsigned long)hr); }
    if (dev && SUCCEEDED(dev->QueryInterface(__uuidof(ID3D11InfoQueue), (void **)&info_queue))) info_queue->SetMuteDebugOutput(TRUE);
#endif
    if (FAILED(hr)) { say("no Direct3D 11 device: 0x%lx", (unsigned long)hr); return 0; }
    ctx->QueryInterface(__uuidof(ID3D11DeviceContext1), (void **)&ctx1); if (GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version")) drop(ctx1); /* ClearView is empty there */ InitializeCriticalSection(&lock_); InitializeConditionVariable(&wake_); HANDLE t = CreateThread(NULL, 1 << 20, worker, NULL, 0, NULL); if (!t) return 0; CloseHandle(t); state = 1; say("a Direct3D 9 program draws straight with the graphics card, level %x", got); return 1;
#else
    return 0;
#endif
}
uint32_t x3dh_new_device(void) { static volatile LONG n; return InterlockedIncrement(&n); }
X3DBlock *x3dh_block(uint32_t device, uint32_t words, uint32_t data_size)
{
    if (words > 1u << 24 || data_size > 1u << 30) return NULL; size_t n = sizeof(X3DBlock) + 64 + (size_t)words * 4 + 32 + data_size; bool own = n >= 1u << 17; X3DBlock *b = (X3DBlock *)(own ? VirtualAlloc(NULL, n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE) : malloc(n)); if (!b) return NULL; b->own = own; b->next = NULL; b->device = device; b->words = words; b->data_size = data_size; b->pictures = 0; b->stream = (uint32_t *)(((uintptr_t)(b + 1) + 31) & ~(uintptr_t)31); b->data = (uint8_t *)(((uintptr_t)(b->stream + words) + 31) & ~(uintptr_t)31); return b;
}
void x3dh_drop(X3DBlock *b) { if (b->own) VirtualFree(b, 0, MEM_RELEASE); else free(b); }
void x3dh_push(X3DBlock *b)
{
    b->pictures = b->words >= 13 && b->stream[b->words - 13] == (X3D_C_PRESENT | 12 << 8); Guard g; waiting_bytes += bytes_of(b); waiting_blocks[b->device]++; waiting_pictures[b->device] += b->pictures; *tail = b; tail = &b->next; WakeConditionVariable(&wake_);
}
void x3dh_waiting(uint32_t device, uint32_t *pictures, uint32_t *blocks) { Guard g; auto p = waiting_pictures.find(device), b = waiting_blocks.find(device); *pictures = p == waiting_pictures.end() ? 0 : p->second; *blocks = b == waiting_blocks.end() ? 0 : b->second; if (*blocks && *blocks < X3D_MANY && waiting_bytes > X3D_MOST_WAITING) *blocks = X3D_MANY; }
const uint8_t *x3dh_read(uint32_t device, uint32_t id, uint32_t *row, uint32_t *lines) { static const uint8_t empty[1] = {}; Guard g; auto a = answers.find(key_of(device, id)); if (a == answers.end()) return NULL; *row = a->second.row; *lines = a->second.lines; return a->second.d.empty() ? empty : a->second.d.data(); }
void x3dh_read_done(uint32_t device, uint32_t id) { Guard g; answers.erase(key_of(device, id)); }
int x3dh_query(uint32_t device, uint32_t id, uint64_t *value) { Guard g; auto a = numbers.find(key_of(device, id)); if (a == numbers.end()) return 0; *value = a->second; numbers.erase(a); return 1; }
int x3dh_pictures(X3DPicture *p, int most) { Guard g; int n = 0; for (auto &o : outs) if (o.second.on && n < most) p[n++] = o.second.p; return n; }

/* ---- For the engine: see struct X3DHost ---- */
static volatile LONG running;
static int t_start(void *device) { int r = x3dh_start(device); if (r) InterlockedExchange(&running, 1); return r; }
static int t_run(int ms, int *something_new)
{
    if (!running) return -1; ID3DDeviceContextState *theirs = NULL; ctx1->SwapDeviceContextState(mine, &theirs); int w = work(ms); ctx1->SwapDeviceContextState(theirs, NULL); if (theirs) theirs->Release(); *something_new = news; news = false; return w;
}
static X3DBlock *t_block(uint32_t device, uint32_t words, uint32_t data_size) { return running ? x3dh_block(device, words, data_size) : NULL; }
static void t_waiting(uint32_t device, uint32_t *pictures, uint32_t *blocks) { if (running) x3dh_waiting(device, pictures, blocks); else *pictures = *blocks = 0; }
static const uint8_t *t_read(uint32_t device, uint32_t id, uint32_t *row, uint32_t *lines) { return running ? x3dh_read(device, id, row, lines) : NULL; }
static int t_query(uint32_t device, uint32_t id, uint64_t *value) { return running ? x3dh_query(device, id, value) : 0; }
static void t_alive(uint32_t device, int64_t ms) { if (!running) return; Guard g; last_call[device] = ms; }
static void t_forget(uint32_t device)
{
    if (!running) return; std::vector<uint32_t> l; { Guard g; for (auto i = last_call.begin(); i != last_call.end();) if (!device || i->first == device) { l.push_back(i->first); i = last_call.erase(i); } else ++i; }
    for (uint32_t d : l) { X3DBlock *b = x3dh_block(d, 1, 0); if (b) { b->stream[0] = X3D_C_END; x3dh_push(b); } } if (!l.empty() && x3dh_ready) x3dh_ready();
}
static int t_devices(void) { if (!running) return 0; Guard g; return (int)last_call.size(); }
static int t_pictures(X3DPicture *p, int most, int64_t ms)
{
    if (!running) return 0; std::vector<uint32_t> old; { Guard g; for (auto &i : last_call) if (ms - i.second > 30000) old.push_back(i.first); } for (uint32_t d : old) { say("a program is gone without a word, device %u", d); t_forget(d); }
    return x3dh_pictures(p, most);
}
#ifdef X3D_OWN_DEVICE
static const char *t_file(uint32_t, uint32_t *size) { *size = 0; return NULL; }
#else       /* files.S */
extern const char x3d_f1[], x3d_f1_end[], x3d_f2[], x3d_f2_end[];
static const char *t_file(uint32_t n, uint32_t *size) { const char *a = n == X3D_F_D3D9_64 ? x3d_f1 : n == X3D_F_D3D9_32 ? x3d_f2 : NULL, *e = n == X3D_F_D3D9_64 ? x3d_f1_end : x3d_f2_end; *size = a ? (uint32_t)(e - a) : 0; return a; }
#endif
/* The programs of the graphics card were kept for as long as a game runs, some thousands of them. */
static void t_tidy(void)
{
    if (!running || !devices.empty()) return;
    for (auto &v : all_vs) if (v.second) { drop(v.second->vs); drop(v.second->il); delete v.second; } for (auto &v : all_ps) if (v.second) { drop(v.second->ps); delete v.second; } for (auto &v : all_gs) if (v.second) { drop(v.second->gs); delete v.second; }
    all_vs.clear(); all_ps.clear(); all_gs.clear(); for (size_t i = shares.size(); i--;) if (!shares[i]->used) share_drop(shares[i]);
}
static void t_counts(X3DCounts *c) { counts.programs = programs_made; counts.kept = all_vs.size() + all_ps.size() + all_gs.size(); counts.programs_ms = programs_ms / 1000.0; *c = counts; counts.longest = 0; }
static void t_hooks(void (*ready)(void), void (*text)(const char *), int (*memory)(uint32_t)) { x3dh_ready = ready; x3dh_say = text; x3dh_room = memory; }
__declspec(dllexport) const X3DHost *x3dh_table(void) { static const X3DHost t = { sizeof(X3DHost), t_start, t_run, x3dh_new_device, t_block, x3dh_push, x3dh_drop, t_waiting, t_read, x3dh_read_done, t_query, t_alive, t_forget, t_devices, t_pictures, t_hooks, t_file, t_counts, t_tidy }; return &t; }
}
