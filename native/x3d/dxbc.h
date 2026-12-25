/* Shader programs: the container that Direct3D 11 wants around them, and a small assembler for programs of Direct3D 9.
   The converter (ShaderConv, Microsoft, MIT license) makes the inside of the container out of a program of Direct3D 9. */
#pragma once
#include <windows.h>
#include <d3d9.h>
#include <stdint.h>
#include <string.h>
#include <vector>
#include <string>

/* ---- The container ---- */
struct Sig { const char *name; uint32_t index, value, type, reg; uint8_t mask, rw; };     /* one value that goes in or out */

static inline uint32_t rol(uint32_t v, int n) { return v << n | v >> (32 - n); }
static void md5_block(uint32_t s[4], const uint8_t *p)
{
    static const uint32_t K[64] = {
        0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501, 0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
        0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8, 0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
        0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70, 0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
        0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1, 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391 };
    static const uint8_t R[16] = { 7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21 };
    uint32_t w[16], a = s[0], b = s[1], c = s[2], d = s[3]; memcpy(w, p, 64);
    for (int i = 0; i < 64; i++) {
        uint32_t f; int g;
        if (i < 16) { f = (b & c) | (~b & d); g = i; } else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) & 15; } else if (i < 48) { f = b ^ c ^ d; g = (3 * i + 5) & 15; } else { f = c ^ (b | ~d); g = (7 * i) & 15; }
        f += a + K[i] + w[g]; a = d; d = c; c = b; b += rol(f, R[(i >> 4) * 4 + (i & 3)]);
    }
    s[0] += a; s[1] += b; s[2] += c; s[3] += d;
}
/* The check number of a container: MD5 with an unusual last block */
static void dxbc_sum(const uint8_t *all, uint32_t size, uint32_t s[4])
{
    const uint8_t *p = all + 20; uint32_t n = size - 20, bits = n * 8, bits2 = bits >> 2 | 1, left = n & 63, i; uint8_t b[64];
    s[0] = 0x67452301; s[1] = 0xefcdab89; s[2] = 0x98badcfe; s[3] = 0x10325476;
    for (i = 0; i + 64 <= n; i += 64) md5_block(s, p + i);
    if (left >= 56) {
        memset(b, 0, 64); memcpy(b, p + i, left); b[left] = 0x80; md5_block(s, b);
        memset(b, 0, 64); memcpy(b, &bits, 4); memcpy(b + 60, &bits2, 4); md5_block(s, b);
    } else { memset(b, 0, 64); memcpy(b, &bits, 4); memcpy(b + 4, p + i, left); b[4 + left] = 0x80; memcpy(b + 60, &bits2, 4); md5_block(s, b); }
}
static void put32(std::vector<uint8_t> &v, uint32_t x) { for (int i = 0; i < 4; i++) v.push_back(x >> (i * 8)); }
static void set32(std::vector<uint8_t> &v, size_t at, uint32_t x) { memcpy(&v[at], &x, 4); }
static std::vector<uint8_t> sig_chunk(const std::vector<Sig> &l)
{
    std::vector<uint8_t> v; std::string names; put32(v, l.size()); put32(v, 8); uint32_t at = 8 + l.size() * 24;
    for (const Sig &s : l) { put32(v, at + names.size()); names += s.name; names += '\0'; put32(v, s.index); put32(v, s.value); put32(v, s.type); put32(v, s.reg); v.push_back(s.mask); v.push_back(s.rw); v.push_back(0); v.push_back(0); }
    v.insert(v.end(), names.begin(), names.end()); while (v.size() & 3) v.push_back(0xab); return v;
}
static std::vector<uint8_t> container(const std::vector<Sig> &in, const std::vector<Sig> &out, const void *code, size_t size)
{
    std::vector<uint8_t> c[3] = { sig_chunk(in), sig_chunk(out), std::vector<uint8_t>((const uint8_t *)code, (const uint8_t *)code + size) }, v;
    { std::vector<uint8_t> &p = c[2]; uint32_t last; memcpy(&last, &p[p.size() - 4], 4); if (last != 0x0100003e) { put32(p, 0x0100003e); set32(p, 4, p.size() / 4); } }      /* the converter leaves the last instruction out: return */
    uint32_t version = 0; memcpy(&version, code, 4); const uint32_t names[3] = { MAKEFOURCC('I', 'S', 'G', 'N'), MAKEFOURCC('O', 'S', 'G', 'N'), (version >> 4 & 15) >= 5 ? (uint32_t)MAKEFOURCC('S', 'H', 'E', 'X') : (uint32_t)MAKEFOURCC('S', 'H', 'D', 'R') };
    put32(v, MAKEFOURCC('D', 'X', 'B', 'C')); for (int i = 0; i < 4; i++) put32(v, 0); put32(v, 1); put32(v, 0); put32(v, 3); for (int i = 0; i < 3; i++) put32(v, 0);
    for (int i = 0; i < 3; i++) { set32(v, 32 + i * 4, v.size()); put32(v, names[i]); put32(v, c[i].size()); v.insert(v.end(), c[i].begin(), c[i].end()); }
    set32(v, 24, v.size()); uint32_t s[4]; dxbc_sum(v.data(), v.size(), s); memcpy(&v[4], s, 16); return v;
}

/* ---- The assembler ---- */
enum { ALL = 15, XYZ = 7, XY = 3, X = 1, Y = 2, Z = 4, W = 8 };
#define SW(a, b, c, d) ((a) | (b) << 2 | (c) << 4 | (d) << 6)
#define NOSW SW(0, 1, 2, 3)
#define XXXX SW(0, 0, 0, 0)
#define YYYY SW(1, 1, 1, 1)
#define ZZZZ SW(2, 2, 2, 2)
#define WWWW SW(3, 3, 3, 3)
struct Asm {
    std::vector<DWORD> c;
    explicit Asm(DWORD version) { c.push_back(version); }
    static DWORD reg(unsigned type, unsigned n) { return 0x80000000u | (type & 7) << 28 | (type & 0x18) << 8 | n; }
    static DWORD R(unsigned n) { return reg(D3DSPR_TEMP, n); }
    static DWORD V(unsigned n) { return reg(D3DSPR_INPUT, n); }
    static DWORD C(unsigned n) { return reg(D3DSPR_CONST, n); }
    static DWORD T(unsigned n) { return reg(D3DSPR_TEXTURE, n); }
    static DWORD S(unsigned n) { return reg(D3DSPR_SAMPLER, n); }
    static DWORD oT(unsigned n) { return reg(D3DSPR_TEXCRDOUT, n); }
    static DWORD oD(unsigned n) { return reg(D3DSPR_ATTROUT, n); }
    static DWORD oPos() { return reg(D3DSPR_RASTOUT, 0); }
    static DWORD oFog() { return reg(D3DSPR_RASTOUT, 1); }
    static DWORD oPts() { return reg(D3DSPR_RASTOUT, 2); }
    static DWORD oC(unsigned n) { return reg(D3DSPR_COLOROUT, n); }
    static DWORD d(DWORD r, unsigned mask = ALL, bool sat = false) { return r | mask << 16 | (sat ? 1u << 20 : 0); }       /* where a result goes */
    static DWORD s(DWORD r, unsigned swizzle = NOSW, unsigned mod = 0) { return r | swizzle << 16 | mod << 24; }            /* mod: 1 negative, 6: 1 - x, 11 without sign */
    void op(unsigned o, std::initializer_list<DWORD> a) { c.push_back(o | (DWORD)a.size() << 24); c.insert(c.end(), a); }
    void def(unsigned n, float x, float y, float z, float w) { DWORD v[4]; float f[4] = { x, y, z, w }; memcpy(v, f, 16); op(D3DSIO_DEF, { d(C(n)), v[0], v[1], v[2], v[3] }); }
    void dcl(unsigned usage, unsigned index, DWORD r) { op(D3DSIO_DCL, { 0x80000000u | usage | index << 16, d(r) }); }
    void dcl_tex(unsigned type, unsigned n) { op(D3DSIO_DCL, { 0x80000000u | type << 27, d(S(n)) }); }                       /* 2: 2D, 3: cube, 4: volume */
    void mov(DWORD a, DWORD b) { op(D3DSIO_MOV, { a, b }); }
    void end() { c.push_back(0xffff); }
};
