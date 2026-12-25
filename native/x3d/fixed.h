/* The fixed functions of Direct3D 9 (matrices, lights, texture stages) as programs for its own shader language */
#pragma once
#include "dxbc.h"

/* ---- Vertices.  Numbers of the constants: ---- */
enum { K_WVP = 0, K_WV = 4, K_N = 7, K_MISC = 10, K_FOG = 11, K_SCALE = 12, K_POINT = 13, K_AMB = 14, K_MDIFF = 15, K_MAMB = 16, K_MSPEC = 17, K_MEMIS = 18, K_LIT = 19, K_PROJ = 20, K_LIGHT = 24, K_TEX = 80, K_BLEND = 112, K_COUNT = 256, BLENDS = 48 };
struct FixedVS {        /* everything that makes another program */
    uint8_t normal, c0, c1, psize, weights, indices;        /* what the vertices have */
    uint8_t light, normalize, local, spec, scale, fog, range, blend;     /* fog: 0 none, 1 exp, 2 exp2, 3 linear; blend: number of matrices, 0: one, + 128 with indices */
    uint8_t mat[4];                                         /* diffuse, ambient, specular, emissive: 0 material, 1 colour 1, 2 colour 2 */
    uint8_t lights[8];                                      /* D3DLIGHTTYPE, 0: end */
    uint8_t outs, tci[8], tn[8], ttf[8];                    /* texture coordinates that go out; for each: where from, how many numbers it has, transform */
};
static std::vector<DWORD> fixed_vs(const FixedVS &k)
{
    typedef Asm A; Asm a(D3DVS_VERSION(2, 0)); const DWORD z = A::C(K_LIT); auto R = A::R; auto C = A::C; auto V = A::V; auto s = [](DWORD r, unsigned sw = NOSW, unsigned mod = 0) { return Asm::s(r, sw, mod); }; auto d = [](DWORD r, unsigned m = ALL, bool sat = false) { return Asm::d(r, m, sat); };
    auto lit0 = s(z, XXXX), lit1 = s(z, YYYY), half = s(z, ZZZZ), two = s(z, WWWW);
    a.def(K_LIT, 0, 1, .5f, 2); a.dcl(D3DDECLUSAGE_POSITION, 0, V(0)); if (k.weights) a.dcl(D3DDECLUSAGE_BLENDWEIGHT, 0, V(1)); if (k.indices) a.dcl(D3DDECLUSAGE_BLENDINDICES, 0, V(2)); if (k.normal) a.dcl(D3DDECLUSAGE_NORMAL, 0, V(3));
    if (k.psize) a.dcl(D3DDECLUSAGE_PSIZE, 0, V(4)); if (k.c0) a.dcl(D3DDECLUSAGE_COLOR, 0, V(5)); if (k.c1) a.dcl(D3DDECLUSAGE_COLOR, 1, V(6)); for (int i = 0; i < 8; i++) if (k.tn[i]) a.dcl(D3DDECLUSAGE_TEXCOORD, i, V(7 + i));
    unsigned n = k.blend & 127;
    /* r0: position seen from the eye, r1: normal */
    if (n) {
        a.mov(d(R(0)), lit0); a.mov(d(R(1)), lit0); a.mov(d(R(9)), lit1);       /* r9.w: what is left of the weights */
        for (unsigned i = 0; i < n; i++) {
            DWORD w = i + 1 < n ? s(V(1), i * 0x55) : s(R(9), WWWW); DWORD rel = 0, adr = A::s(A::reg(D3DSPR_ADDR, 0), XXXX);
            if (k.blend & 128) { a.op(D3DSIO_MUL, { d(R(8), X), s(V(2), i * 0x55), s(C(K_MISC), YYYY) }); a.op(D3DSIO_MOVA, { d(A::reg(D3DSPR_ADDR, 0), X), s(R(8), XXXX) }); rel = 1 << 13; }
            for (unsigned r = 0; r < 3; r++) {
                unsigned c = K_BLEND + r + (rel ? 0 : i * 3); DWORD src = s(C(c)) | rel, dst = d(R(6), 1 << r), dst2 = d(R(7), 1 << r);
                if (rel) { a.op(D3DSIO_DP4, { dst, s(V(0)), src, adr }); if (k.normal) a.op(D3DSIO_DP3, { dst2, s(V(3)), src, adr }); } else { a.op(D3DSIO_DP4, { dst, s(V(0)), src }); if (k.normal) a.op(D3DSIO_DP3, { dst2, s(V(3)), src }); }
            }
            a.op(D3DSIO_MAD, { d(R(0), XYZ), s(R(6)), w, s(R(0)) }); if (k.normal) a.op(D3DSIO_MAD, { d(R(1), XYZ), s(R(7)), w, s(R(1)) });
            if (i + 1 < n) a.op(D3DSIO_ADD, { d(R(9), W), s(R(9), WWWW), s(V(1), i * 0x55, 1) });
        }
        a.mov(d(R(0), W), lit1); for (unsigned r = 0; r < 4; r++) a.op(D3DSIO_DP4, { d(R(5), 1 << r), s(R(0)), s(C(K_PROJ + r)) }); a.mov(d(A::oPos()), s(R(5)));
    } else {
        for (unsigned r = 0; r < 4; r++) a.op(D3DSIO_DP4, { d(R(5), 1 << r), s(V(0)), s(C(K_WVP + r)) }); a.mov(d(A::oPos()), s(R(5)));
        for (unsigned r = 0; r < 3; r++) a.op(D3DSIO_DP4, { d(R(0), 1 << r), s(V(0)), s(C(K_WV + r)) }); a.mov(d(R(0), W), lit1);
        if (k.normal) for (unsigned r = 0; r < 3; r++) a.op(D3DSIO_DP3, { d(R(1), 1 << r), s(V(3)), s(C(K_N + r)) }); else a.mov(d(R(1)), lit0);
    }
    if (k.normal && k.normalize) { a.op(D3DSIO_NRM, { d(R(2), XYZ), s(R(1)) }); a.mov(d(R(1), XYZ), s(R(2))); }
    /* colours */
    auto src = [&](int i) -> DWORD { static const int m[] = { K_MDIFF, K_MAMB, K_MSPEC, K_MEMIS }; if (k.mat[i] == 1 && k.c0) return V(5); if (k.mat[i] == 2 && k.c1) return V(6); return C(m[i]); };
    if (k.light) {
        a.mov(d(R(3)), lit0); a.mov(d(R(4)), lit0); a.mov(d(R(5)), lit0);       /* diffuse, specular, ambient */
        if (k.spec) { if (k.local) a.op(D3DSIO_NRM, { d(R(2), XYZ), s(R(0), NOSW, 1) }); else { a.mov(d(R(2), XY), lit0); a.mov(d(R(2), Z), s(z, YYYY, 1)); } }
        for (int i = 0; i < 8 && k.lights[i]; i++) {
            unsigned b = K_LIGHT + i * 7; DWORD att = s(R(8), XXXX);
            if (k.lights[i] == D3DLIGHT_DIRECTIONAL) { a.mov(d(R(6), XYZ), s(C(b))); a.mov(d(R(8), X), lit1); }
            else {
                a.op(D3DSIO_ADD, { d(R(6), XYZ), s(C(b)), s(R(0), NOSW, 1) }); a.op(D3DSIO_DP3, { d(R(7), X), s(R(6)), s(R(6)) }); a.op(D3DSIO_RSQ, { d(R(7), Y), s(R(7), XXXX) });
                a.op(D3DSIO_MUL, { d(R(6), XYZ), s(R(6)), s(R(7), YYYY) }); a.op(D3DSIO_MUL, { d(R(7), Z), s(R(7), XXXX), s(R(7), YYYY) });
                a.op(D3DSIO_MAD, { d(R(8), X), s(C(b + 4), ZZZZ), s(R(7), ZZZZ), s(C(b + 4), YYYY) }); a.op(D3DSIO_MAD, { d(R(8), X), s(R(8), XXXX), s(R(7), ZZZZ), s(C(b + 4), XXXX) });
                a.op(D3DSIO_RCP, { d(R(8), X), s(R(8), XXXX) }); a.op(D3DSIO_SGE, { d(R(8), Y), s(C(b + 4), WWWW), s(R(7), ZZZZ) }); a.op(D3DSIO_MUL, { d(R(8), X), s(R(8), XXXX), s(R(8), YYYY) });
                if (k.lights[i] == D3DLIGHT_SPOT) {
                    a.op(D3DSIO_DP3, { d(R(8), Y), s(R(6), NOSW, 1), s(C(b + 5)) }); a.op(D3DSIO_ADD, { d(R(8), Y), s(R(8), YYYY), s(C(b + 6), YYYY, 1) }); a.op(D3DSIO_MUL, { d(R(8), Y), s(R(8), YYYY), s(C(b + 6), ZZZZ) });
                    a.op(D3DSIO_MAX, { d(R(8), Y), s(R(8), YYYY), s(C(b + 6), WWWW) }); a.op(D3DSIO_MIN, { d(R(8), Y), s(R(8), YYYY), lit1 }); a.op(D3DSIO_POW, { d(R(8), Z), s(R(8), YYYY), s(C(b + 5), WWWW) });
                    a.op(D3DSIO_SLT, { d(R(8), W), s(C(b + 6), WWWW), s(R(8), YYYY) }); a.op(D3DSIO_MUL, { d(R(8), Z), s(R(8), ZZZZ), s(R(8), WWWW) }); a.op(D3DSIO_MUL, { d(R(8), X), s(R(8), XXXX), s(R(8), ZZZZ) });
                }
            }
            a.op(D3DSIO_DP3, { d(R(7), W), s(R(1)), s(R(6)) }); a.op(D3DSIO_MAX, { d(R(7), W), s(R(7), WWWW), lit0 }); a.op(D3DSIO_MUL, { d(R(9), X), s(R(7), WWWW), att });
            a.op(D3DSIO_MAD, { d(R(3), XYZ), s(R(9), XXXX), s(C(b + 1)), s(R(3)) }); a.op(D3DSIO_MAD, { d(R(5), XYZ), att, s(C(b + 3)), s(R(5)) });
            if (k.spec) {
                a.op(D3DSIO_ADD, { d(R(10), XYZ), s(R(6)), s(R(2)) }); a.op(D3DSIO_NRM, { d(R(11), XYZ), s(R(10)) }); a.op(D3DSIO_DP3, { d(R(9), Y), s(R(1)), s(R(11)) }); a.op(D3DSIO_MAX, { d(R(9), Y), s(R(9), YYYY), s(C(K_MISC), ZZZZ) });
                a.op(D3DSIO_POW, { d(R(9), Z), s(R(9), YYYY), s(C(K_MISC), XXXX) }); a.op(D3DSIO_SLT, { d(R(9), W), lit0, s(R(7), WWWW) }); a.op(D3DSIO_MUL, { d(R(9), Z), s(R(9), ZZZZ), s(R(9), WWWW) }); a.op(D3DSIO_MUL, { d(R(9), Z), s(R(9), ZZZZ), att });
                a.op(D3DSIO_MAD, { d(R(4), XYZ), s(R(9), ZZZZ), s(C(b + 2)), s(R(4)) });
            }
        }
        a.op(D3DSIO_ADD, { d(R(5), XYZ), s(R(5)), s(C(K_AMB)) }); a.op(D3DSIO_MAD, { d(R(6), XYZ), s(R(5)), s(src(1)), s(src(3)) }); a.mov(d(R(7)), s(src(0))); a.op(D3DSIO_MAD, { d(R(6), XYZ), s(R(3)), s(R(7)), s(R(6)) });
        a.op(D3DSIO_MAX, { d(R(6), XYZ), s(R(6)), lit0 }); a.op(D3DSIO_MIN, { d(R(6), XYZ), s(R(6)), lit1 }); a.mov(d(R(6), W), s(R(7), WWWW)); a.mov(d(A::oD(0)), s(R(6)));
        if (k.spec) { a.op(D3DSIO_MUL, { d(R(7), XYZ), s(R(4)), s(src(2)) }); a.op(D3DSIO_MIN, { d(R(7), XYZ), s(R(7)), lit1 }); a.mov(d(R(7), W), k.c1 ? s(V(6), WWWW) : lit0); a.mov(d(A::oD(1)), s(R(7))); }
        else if (k.c1) { a.mov(d(R(7), XYZ), lit0); a.mov(d(R(7), W), s(V(6), WWWW)); a.mov(d(A::oD(1)), s(R(7))); } else a.mov(d(A::oD(1)), lit0);
    } else { a.mov(d(A::oD(0)), k.c0 ? s(V(5)) : lit1); a.mov(d(A::oD(1)), k.c1 ? s(V(6)) : lit0); }
    if (k.fog) {
        DWORD dist = s(R(7), XXXX), f = d(R(7), X); if (k.range) { a.op(D3DSIO_DP3, { f, s(R(0)), s(R(0)) }); a.op(D3DSIO_RSQ, { d(R(7), Y), dist }); a.op(D3DSIO_MUL, { f, dist, s(R(7), YYYY) }); } else a.op(D3DSIO_ABS, { f, s(R(0), ZZZZ) });
        if (k.fog == D3DFOG_LINEAR) { a.op(D3DSIO_ADD, { f, s(C(K_FOG), YYYY), s(R(7), XXXX, 1) }); a.op(D3DSIO_MUL, { f, dist, s(C(K_FOG), WWWW) }); }
        else { a.op(D3DSIO_MUL, { f, dist, s(C(K_FOG), ZZZZ) }); if (k.fog == D3DFOG_EXP2) a.op(D3DSIO_MUL, { f, dist, dist }); a.op(D3DSIO_MUL, { f, dist, s(C(K_MISC), WWWW) }); a.op(D3DSIO_EXP, { d(R(7), Y), s(R(7), XXXX, 1) }); a.mov(f, s(R(7), YYYY)); }
        a.op(D3DSIO_MAX, { f, dist, lit0 }); a.op(D3DSIO_MIN, { f, dist, lit1 }); a.mov(d(A::oFog()), dist);
    }
    if (k.psize || k.scale) {
        a.mov(d(R(7), X), k.psize ? s(V(4), XXXX) : s(C(K_SCALE), WWWW));
        if (k.scale) {
            a.op(D3DSIO_DP3, { d(R(8), X), s(R(0)), s(R(0)) }); a.op(D3DSIO_RSQ, { d(R(8), Y), s(R(8), XXXX) }); a.op(D3DSIO_MUL, { d(R(8), Y), s(R(8), XXXX), s(R(8), YYYY) }); a.op(D3DSIO_MAD, { d(R(8), Z), s(C(K_SCALE), ZZZZ), s(R(8), XXXX), s(C(K_SCALE), XXXX) });
            a.op(D3DSIO_MAD, { d(R(8), Z), s(C(K_SCALE), YYYY), s(R(8), YYYY), s(R(8), ZZZZ) }); a.op(D3DSIO_RSQ, { d(R(8), Z), s(R(8), ZZZZ) }); a.op(D3DSIO_MUL, { d(R(7), X), s(R(7), XXXX), s(R(8), ZZZZ) }); a.op(D3DSIO_MUL, { d(R(7), X), s(R(7), XXXX), s(C(K_POINT), ZZZZ) });
        }
        a.op(D3DSIO_MAX, { d(R(7), X), s(R(7), XXXX), s(C(K_POINT), XXXX) }); a.op(D3DSIO_MIN, { d(R(7), X), s(R(7), XXXX), s(C(K_POINT), YYYY) }); a.mov(d(A::oPts()), s(R(7), XXXX));
    }
    for (int i = 0; i < 8; i++) if (k.outs >> i & 1) {
        unsigned from = k.tci[i] >> 4, idx = k.tci[i] & 7, count = k.ttf[i] & 7, have = 4;
        if (!from) {
            have = k.tn[idx]; if (!have) { a.mov(d(A::oT(i)), lit0); continue; }
            a.mov(d(R(6)), s(V(7 + idx))); if (count) { if (have == 1) { a.mov(d(R(6), Y), lit1); a.mov(d(R(6), Z | W), lit0); } if (have == 2) { a.mov(d(R(6), Z), lit1); a.mov(d(R(6), W), lit0); } if (have == 3) a.mov(d(R(6), W), lit1); }
        } else if (from == 1) { a.mov(d(R(6), XYZ), s(R(1))); a.mov(d(R(6), W), lit1); } else if (from == 2) a.mov(d(R(6)), s(R(0)));
        else {
            a.op(D3DSIO_NRM, { d(R(7), XYZ), s(R(0)) }); a.op(D3DSIO_DP3, { d(R(8), X), s(R(7)), s(R(1)) }); a.op(D3DSIO_MUL, { d(R(8), X), s(R(8), XXXX), two }); a.op(D3DSIO_MAD, { d(R(6), XYZ), s(R(1)), s(R(8), XXXX, 1), s(R(7)) }); a.mov(d(R(6), W), lit1);      /* mirrored at the normal */
            if (from == 4) {        /* a picture of a ball */
                a.mov(d(R(8), XYZ), s(R(6))); a.op(D3DSIO_ADD, { d(R(8), Z), s(R(8), ZZZZ), lit1 }); a.op(D3DSIO_DP3, { d(R(8), W), s(R(8)), s(R(8)) }); a.op(D3DSIO_RSQ, { d(R(8), W), s(R(8), WWWW) }); a.op(D3DSIO_MUL, { d(R(8), W), s(R(8), WWWW), half });
                a.op(D3DSIO_MAD, { d(R(6), XY), s(R(6)), s(R(8), WWWW), half }); a.mov(d(R(6), Z), lit0); a.mov(d(R(6), W), lit1);
            }
        }
        if (count) { for (unsigned r = 0; r < 4; r++) a.op(D3DSIO_DP4, { d(R(7), 1 << r), s(R(6)), s(C(K_TEX + i * 4 + r)) }); a.mov(d(R(6)), s(R(7))); have = count; }
        if ((k.ttf[i] & 128) && have < 4) a.mov(d(R(6), W), s(R(6), (have - 1) * 0x55));      /* the last number divides the others */
        a.mov(d(A::oT(i)), s(R(6)));
    }
    a.end(); return a.c;
}

/* ---- Pixels ---- */
struct FixedStage { uint8_t cop, c0, c1, c2, aop, a0, a1, a2, temp, tex, proj, pad; };      /* tex: 0 none, 2 2D, 3 cube, 4 volume */
struct FixedPS { FixedStage s[8]; uint8_t spec, pad[3]; };
enum { P_FACTOR = 0, P_CONST = 1, P_BUMP = 9, P_LUM = 17, P_L1 = 30, P_L2 = 31, P_COUNT = 32 };
static bool uses_texture(const FixedStage &t)
{
    auto is = [](uint8_t a) { return (a & 15) == D3DTA_TEXTURE; };
    if (t.cop == D3DTOP_BLENDTEXTUREALPHA || t.cop == D3DTOP_BLENDTEXTUREALPHAPM || t.cop == D3DTOP_BUMPENVMAP || t.cop == D3DTOP_BUMPENVMAPLUMINANCE || t.aop == D3DTOP_BLENDTEXTUREALPHA) return true;
    return (t.cop != D3DTOP_SELECTARG2 && is(t.c1)) || (t.cop != D3DTOP_SELECTARG1 && is(t.c2)) || ((t.cop == D3DTOP_MULTIPLYADD || t.cop == D3DTOP_LERP) && is(t.c0)) ||
           (t.aop != D3DTOP_DISABLE && ((t.aop != D3DTOP_SELECTARG2 && is(t.a1)) || (t.aop != D3DTOP_SELECTARG1 && is(t.a2)) || ((t.aop == D3DTOP_MULTIPLYADD || t.aop == D3DTOP_LERP) && is(t.a0))));
}
static std::vector<DWORD> fixed_ps(const FixedPS &k)
{
    typedef Asm A; Asm a(D3DPS_VERSION(2, 0)); const DWORD z = A::C(P_L1), z2 = A::C(P_L2); auto R = A::R; auto C = A::C; auto s = [](DWORD r, unsigned sw = NOSW, unsigned mod = 0) { return Asm::s(r, sw, mod); }; auto d = [](DWORD r, unsigned m = ALL, bool sat = false) { return Asm::d(r, m, sat); }; auto lit0 = s(z, XXXX), lit1 = s(z, YYYY), half = s(z, ZZZZ), two = s(z, WWWW), four = s(z2, XXXX);
    a.def(P_L1, 0, 1, .5f, 2); a.def(P_L2, 4, 0, 0, 0);
    a.op(D3DSIO_DCL, { 0x80000000u, d(A::V(0)) }); a.op(D3DSIO_DCL, { 0x80000000u, d(A::V(1)) });
    int last = 0; while (last < 8 && k.s[last].cop != D3DTOP_DISABLE) last++;
    for (int i = 0; i < last; i++) if (k.s[i].tex && uses_texture(k.s[i])) { a.op(D3DSIO_DCL, { 0x80000000u, d(A::T(i)) }); a.dcl_tex(k.s[i].tex, i); }
    a.mov(d(R(0)), s(A::V(0))); a.mov(d(R(1)), lit0); int bump = -1;
    for (int i = 0; i < last; i++) {
        const FixedStage &t = k.s[i]; bool tex = t.tex && uses_texture(t);
        if (tex) {
            if (bump >= 0) {        /* the stage before moves the place where this texture is read */
                a.mov(d(R(8)), s(A::T(i))); if (t.proj) { a.op(D3DSIO_RCP, { d(R(9), W), s(R(8), WWWW) }); a.op(D3DSIO_MUL, { d(R(8), XYZ), s(R(8)), s(R(9), WWWW) }); a.mov(d(R(8), W), lit1); }
                a.op(D3DSIO_MUL, { d(R(9), XY), s(R(7), XXXX), s(C(P_BUMP + bump)) }); a.op(D3DSIO_MAD, { d(R(9), XY), s(R(7), YYYY), s(C(P_BUMP + bump), SW(2, 3, 2, 3)), s(R(9)) }); a.op(D3DSIO_ADD, { d(R(8), XY), s(R(8)), s(R(9)) });
                a.op(D3DSIO_TEX, { d(R(2)), s(R(8)), s(A::S(i)) });
                if (k.s[bump].cop == D3DTOP_BUMPENVMAPLUMINANCE) { a.op(D3DSIO_MAD, { d(R(9), Z, true), s(R(7), ZZZZ), s(C(P_LUM + bump), XXXX), s(C(P_LUM + bump), YYYY) }); a.op(D3DSIO_MUL, { d(R(2), XYZ), s(R(2)), s(R(9), ZZZZ) }); }
            } else a.op(D3DSIO_TEX | (t.proj ? 1u << 16 : 0), { d(R(2)), s(A::T(i)), s(A::S(i)) });
        } else a.mov(d(R(2)), lit1);
        bump = -1;
        if (t.cop == D3DTOP_BUMPENVMAP || t.cop == D3DTOP_BUMPENVMAPLUMINANCE) { a.mov(d(R(7)), s(R(2))); bump = i; if (t.aop == D3DTOP_DISABLE) continue; }
        /* arguments to r3, r4, r5 (1, 2, 0): colours to xyz, transparency to w */
        auto arg = [&](unsigned r, uint8_t g, unsigned mask) {
            DWORD q; switch (g & 15) { case D3DTA_DIFFUSE: q = A::V(0); break; case D3DTA_CURRENT: q = R(0); break; case D3DTA_TEXTURE: q = R(2); break; case D3DTA_TFACTOR: q = C(P_FACTOR); break; case D3DTA_SPECULAR: q = A::V(1); break; case D3DTA_TEMP: q = R(1); break; default: q = C(P_CONST + i); }
            unsigned sw = (g & D3DTA_ALPHAREPLICATE) || mask == W ? WWWW : NOSW; if (g & D3DTA_COMPLEMENT) a.op(D3DSIO_ADD, { d(R(r), mask), lit1, s(q, sw, 1) }); else a.mov(d(R(r), mask), s(q, sw));
        };
        auto three = [](uint8_t o) { return o == D3DTOP_MULTIPLYADD || o == D3DTOP_LERP; };
        auto combine = [&](uint8_t o, unsigned m, uint8_t g1) {
            DWORD x = s(R(3)), y = s(R(4)), c = s(R(5)), o7 = d(R(6), m, true), t7 = d(R(6), m); if (m == W) { x = s(R(3), WWWW); y = s(R(4), WWWW); c = s(R(5), WWWW); }
            auto blend = [&](DWORD q) { a.op(D3DSIO_LRP, { o7, q, x, y }); };
            auto own = [&]() { arg(9, g1, W); return s(R(9), WWWW); };      /* the transparency of the first colour */
            switch (o) {
            case D3DTOP_SELECTARG1: a.mov(o7, x); break; case D3DTOP_SELECTARG2: a.mov(o7, y); break;
            case D3DTOP_MODULATE: a.op(D3DSIO_MUL, { o7, x, y }); break;
            case D3DTOP_MODULATE2X: a.op(D3DSIO_MUL, { t7, x, y }); a.op(D3DSIO_MUL, { o7, s(R(6)), two }); break;
            case D3DTOP_MODULATE4X: a.op(D3DSIO_MUL, { t7, x, y }); a.op(D3DSIO_MUL, { o7, s(R(6)), four }); break;
            case D3DTOP_ADD: a.op(D3DSIO_ADD, { o7, x, y }); break;
            case D3DTOP_ADDSIGNED: a.op(D3DSIO_ADD, { t7, x, y }); a.op(D3DSIO_ADD, { o7, s(R(6)), s(z, ZZZZ, 1) }); break;
            case D3DTOP_ADDSIGNED2X: a.op(D3DSIO_ADD, { t7, x, y }); a.op(D3DSIO_ADD, { t7, s(R(6)), s(z, ZZZZ, 1) }); a.op(D3DSIO_MUL, { o7, s(R(6)), two }); break;
            case D3DTOP_SUBTRACT: a.op(D3DSIO_ADD, { o7, x, y | 1u << 24 }); break;
            case D3DTOP_ADDSMOOTH: a.op(D3DSIO_ADD, { d(R(9), m), lit1, x | 1u << 24 }); a.op(D3DSIO_MAD, { o7, s(R(9)), y, x }); break;
            case D3DTOP_BLENDDIFFUSEALPHA: blend(s(A::V(0), WWWW)); break; case D3DTOP_BLENDTEXTUREALPHA: blend(s(R(2), WWWW)); break; case D3DTOP_BLENDFACTORALPHA: blend(s(C(P_FACTOR), WWWW)); break; case D3DTOP_BLENDCURRENTALPHA: blend(s(R(0), WWWW)); break;
            case D3DTOP_BLENDTEXTUREALPHAPM: a.op(D3DSIO_ADD, { d(R(9), W), lit1, s(R(2), WWWW, 1) }); a.op(D3DSIO_MAD, { o7, y, s(R(9), WWWW), x }); break;
            case D3DTOP_MODULATEALPHA_ADDCOLOR: a.op(D3DSIO_MAD, { o7, own(), y, x }); break;
            case D3DTOP_MODULATECOLOR_ADDALPHA: { DWORD q = own(); a.op(D3DSIO_MAD, { o7, x, y, q }); break; }
            case D3DTOP_MODULATEINVALPHA_ADDCOLOR: own(); a.op(D3DSIO_ADD, { d(R(9), W), lit1, s(R(9), WWWW, 1) }); a.op(D3DSIO_MAD, { o7, s(R(9), WWWW), y, x }); break;
            case D3DTOP_MODULATEINVCOLOR_ADDALPHA: own(); a.op(D3DSIO_ADD, { d(R(9), XYZ), lit1, x | 1u << 24 }); a.op(D3DSIO_MAD, { o7, s(R(9)), y, s(R(9), WWWW) }); break;
            case D3DTOP_DOTPRODUCT3: a.op(D3DSIO_ADD, { d(R(9), XYZ), s(R(3)), s(z, ZZZZ, 1) }); a.op(D3DSIO_ADD, { d(R(10), XYZ), s(R(4)), s(z, ZZZZ, 1) }); a.op(D3DSIO_DP3, { d(R(9)), s(R(9)), s(R(10)) }); a.op(D3DSIO_MUL, { d(R(6), ALL, true), s(R(9)), four }); break;
            case D3DTOP_MULTIPLYADD: a.op(D3DSIO_MAD, { o7, x, y, c }); break; case D3DTOP_LERP: a.op(D3DSIO_LRP, { o7, c, x, y }); break;
            default: a.mov(o7, m == W ? s(R(0), WWWW) : s(R(0)));
            }
        };
        if (bump < 0) { arg(3, t.c1, XYZ); arg(4, t.c2, XYZ); if (three(t.cop)) arg(5, t.c0, XYZ); }
        if (t.aop != D3DTOP_DISABLE) { arg(3, t.a1, W); arg(4, t.a2, W); if (three(t.aop)) arg(5, t.a0, W); }
        if (t.aop != D3DTOP_DISABLE && t.cop != D3DTOP_DOTPRODUCT3) combine(t.aop, W, t.a1); else if (t.cop != D3DTOP_DOTPRODUCT3) a.mov(d(R(6), W), s(R(0), WWWW));
        if (bump < 0) combine(t.cop, XYZ, t.c1); else a.mov(d(R(6), XYZ), s(R(0)));
        a.mov(d(R(t.temp ? 1 : 0)), s(R(6)));
    }
    if (k.spec) { a.op(D3DSIO_ADD, { d(R(0), XYZ, true), s(R(0)), s(A::V(1)) }); }
    (void)half; a.mov(d(A::oC(0)), s(R(0))); a.end(); return a.c;
}
