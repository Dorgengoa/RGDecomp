/* rg-override: replaces game/src/main/gfx/SunFlareDrawQuadsMaybe_17b390.cpp sha256 54964c2fdea29e3242d91e0ca18f9782fca2b46b16b749d7a4c56f2c9dd8b237
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
#include "types.h"
#include "port/rg2d.h"
#pragma divbyzerocheck on

typedef struct Mgr {
    u8 pad0[0x3BA0];
    s32 tex;
} Mgr;

extern "C" {
f32 Cosf_128d30(f32);
f32 Sinf_128fd0(f32);
void DrawListAddTexLoad_1418c0(Mgr *, s32, f32);
void DrawListEndPrim_141a20(Mgr *);
s32 DrawListBeginPrim_141b00(Mgr *);
void DrawListAddEnv_1421d0(Mgr *);
void DrawEnvPop_144800(Mgr *);
void DrawEnvPush_144830(Mgr *);
void DrawEnvSetFrameFromDesc_144fe0(Mgr *, s32, s32);
s32 DrawEnvGetHeight_1451d0(Mgr *);
s32 DrawEnvGetWidth_1451e0(Mgr *);
s32 NameTableFindByName_159fb0(s32, s32, s32);
Mgr *GetDrawCtx_15de80(void);
f32 sqrtf(f32);

#define ZERO(v, n) { u8 *p_ = (u8 *)(v); u32 n_ = (n); if (p_) { while (n_) { *p_ = 0; n_--; p_++; } } }
/* ZERO plus a copy `d = s` inside its `if (p_)` arm: a second reaching def keeps cl's copy of col
   alive to RA, where it coalesces into col's node -> col's spill object is the 16-aligned 0x150 (s88m). */
#define ZEROC(v, n, d, s) { u8 *p_ = (u8 *)(v); u32 n_ = (n); if (p_) { d = s; while (n_) { *p_ = 0; n_--; p_++; } } }

extern f32 D_0047D248;
extern f32 D_0047D804;
extern f32 D_0047D84C;
}

extern "C" void SunFlareDrawQuadsMaybe_17b390(s32 *pt, f32 *col, s32 fmt, s32 tA, s32 tB, f32 unused) {
    s32 bufs[2];
    s32 rv[2];
    Mgr *mgr;
    s32 tex;
    s32 W;
    s32 H;
    s32 b1;
    s32 b2;
    s32 c;
    s32 z;
    s32 w;
    s32 h;
    s32 sc;
    s32 pass;
    s32 k;
    s32 cx;
    s32 cy;
    s32 W16;
    s32 H16;
    s32 v;
    s32 x;
    s32 y;
    s32 *pb;
    s32 *pa;
    s32 cur;
    s32 ri;
    f32 dx;
    f32 dy;
    f32 d;
    f32 t;
    f32 a;
    f32 ang;
    f32 *cl;

    cl = col;
    mgr = GetDrawCtx_15de80();
    tex = mgr->tex;
    W = DrawEnvGetWidth_1451e0(mgr);
    H = DrawEnvGetHeight_1451d0(mgr);
    dx = (f32)pt[0] / 16.0f - (f32)(W / 2);
    dy = (f32)pt[1] / 16.0f - (f32)(H / 2);
    d = sqrtf(dx * dx + dy * dy);
    if (!(d <= (f32)W)) return;
    DrawListAddTexLoad_1418c0(mgr, fmt, 1.0f);
    b1 = NameTableFindByName_159fb0(tex, tA, fmt);
    b2 = NameTableFindByName_159fb0(tex, tB, fmt);
    if (b1 == 0 || b2 == 0) return;
    DrawEnvPush_144830(mgr);
    DrawEnvSetFrameFromDesc_144fe0(mgr, b1, 0);
    DrawListAddEnv_1421d0(mgr);
    c = DrawListBeginPrim_141b00(mgr);
    rg2d_origin_mode(RG2D_H(c), 0);
    rg2d_ztest_on(RG2D_H(c), 0);
    rg2d_zwrite_mask(RG2D_H(c), 1);
    rg2d_ztest(RG2D_H(c), 0);
    rg2d_blend_on(RG2D_H(c), 0);
    rg2d_atest_on(RG2D_H(c), 0);
    rg2d_textured(RG2D_H(c), 0);
    rg2d_zwrite_mask(RG2D_H(c), 1);
    rg2d_blend_on(RG2D_H(c), 0);
    rg2d_ztest_on(RG2D_H(c), 0);
    rg2d_fog(RG2D_H(c), 0);
    rg2d_atest_on(RG2D_H(c), 0);
    rg2d_textured(RG2D_H(c), 0);
    rg2d_gouraud(RG2D_H(c), 1);
    rg2d_filter(RG2D_H(c), 1);
    rg2d_ztest_on(RG2D_H(c), 0);
    rg2d_prims(RG2D_H(c), RG2D_SPRITE);
    rg2d_rgbaq(RG2D_H(c), 0, 0, 0, 0x80);
    rg2d_xy(RG2D_H(c), 0, 0, 0);
    rg2d_xy(RG2D_H(c), W, H, 0);
    rg2d_flush(RG2D_H(c));
    rg2d_ztest_on(RG2D_H(c), 1);
    rg2d_prims(RG2D_H(c), RG2D_SPRITE);
    rg2d_rgbaq(RG2D_H(c), 0x80, 0x80, 0x80, 0x80);
    z = pt[2];
    rg2d_xy(RG2D_H(c), 0, 0, z);
    rg2d_xy(RG2D_H(c), W, H, z);
    rg2d_flush(RG2D_H(c));
    DrawListEndPrim_141a20(mgr);
    ZERO(bufs, 8);
    bufs[0] = b1;
    bufs[1] = b2;
    cur = 1;
    w = W;
    h = H;
    sc = 1;
    pass = 0;
    do {
        DrawEnvSetFrameFromDesc_144fe0(mgr, bufs[cur], 0);
        DrawListAddEnv_1421d0(mgr);
        c = DrawListBeginPrim_141b00(mgr);
        rg2d_origin_mode(RG2D_H(c), 0);
        rg2d_ztest_on(RG2D_H(c), 0);
        rg2d_zwrite_mask(RG2D_H(c), 1);
        rg2d_ztest(RG2D_H(c), 0);
        rg2d_blend_on(RG2D_H(c), 0);
        rg2d_atest_on(RG2D_H(c), 0);
        rg2d_textured(RG2D_H(c), 0);
        rg2d_textured(RG2D_H(c), 1);
        rg2d_gouraud(RG2D_H(c), 1);
        rg2d_filter(RG2D_H(c), 1);
        rg2d_prims(RG2D_H(c), RG2D_SPRITE);
        rg2d_texa(RG2D_H(c), 0x80, 0, 0x80);
        cur = (u8)!cur;
        rg2d_texture_node(RG2D_H(c), RG2D_H(bufs[cur]));
        rg2d_rgbaq(RG2D_H(c), 0x80, 0x80, 0x80, 0x80);
        rg2d_uv16(RG2D_H(c), 8, 8);
        rg2d_xy16(RG2D_H(c), 0, 0, 0);
        rg2d_uv16(RG2D_H(c), w * 16 + 8, h * 16 + 8);
        rg2d_xy16(RG2D_H(c), w * 8, h * 8, 0);
        rg2d_flush(RG2D_H(c));
        DrawListEndPrim_141a20(mgr);
        w /= 2;
        h /= 2;
        cur = (u8)cur;
        pass++;
        sc <<= 1;
    } while (pass < 3);
    cur = (u8)!cur;
    pb = &bufs[!cur];
    DrawEnvSetFrameFromDesc_144fe0(mgr, *pb, 0);
    DrawListAddEnv_1421d0(mgr);
    c = DrawListBeginPrim_141b00(mgr);
    rg2d_origin_mode(RG2D_H(c), 0);
    rg2d_ztest_on(RG2D_H(c), 0);
    rg2d_zwrite_mask(RG2D_H(c), 1);
    rg2d_ztest(RG2D_H(c), 0);
    rg2d_blend_on(RG2D_H(c), 0);
    rg2d_atest_on(RG2D_H(c), 0);
    rg2d_textured(RG2D_H(c), 0);
    rg2d_gouraud(RG2D_H(c), 1);
    rg2d_filter(RG2D_H(c), 1);
    rg2d_textured(RG2D_H(c), 1);
    rg2d_prims(RG2D_H(c), RG2D_SPRITE);
    pa = &bufs[cur];
    rg2d_texture_node(RG2D_H(c), RG2D_H(*pa));
    rg2d_rgbaq(RG2D_H(c), 0x80, 0x80, 0x80, 0x80);
    rg2d_uv(RG2D_H(c), 0, 0);
    rg2d_xy(RG2D_H(c), 0, 0, 0);
    rg2d_uv(RG2D_H(c), w, h);
    rg2d_xy(RG2D_H(c), w, h, 0);
    rg2d_flush(RG2D_H(c));
    rg2d_blend_on(RG2D_H(c), 1);
    rg2d_blend_mode(RG2D_H(c), 2);
    rg2d_prims(RG2D_H(c), RG2D_SPRITE);
    rg2d_texture_node(RG2D_H(c), RG2D_H(*pa));
    {
    s32 ox[8] __attribute__((aligned(16))) = {18, 31, -15, -31, -17, -31, 13, 38};
    s32 oy[8] __attribute__((aligned(16))) = {17, 34, -18, -36, 14, 30, -16, -29};

    rg2d_rgbaq(RG2D_H(c), 100, 100, 100, 100);
    H16 = h * 16;
    W16 = w * 16;
    for (k = 0; k < 8; k++) {
        ox[k] -= 16;
        oy[k] -= 16;
        rg2d_uv(RG2D_H(c), 0, 0);
        v = ox[k];
        rg2d_xy16(RG2D_H(c), v, oy[k], 0);
        rg2d_uv(RG2D_H(c), w, h);
        rg2d_xy16(RG2D_H(c), W16 + v, H16 + v, 0);
    }
    rg2d_flush(RG2D_H(c));
    rg2d_blend_on(RG2D_H(c), 1);
    rg2d_textured(RG2D_H(c), 0);
    rg2d_blend_mode(RG2D_H(c), 3);
    cx = pt[0] / sc;
    cy = pt[1] / sc;
    ZEROC(rv, 8, cl, col);
    rv[0] = (w + h) * 6;
    rv[1] = rv[0] - w;
    rg2d_prims(RG2D_H(c), RG2D_SPRITE);
    rg2d_rgbaq(RG2D_H(c), 0, 0, 0, 0);
    rg2d_xy(RG2D_H(c), 0, 0, 0);
    rg2d_xy(RG2D_H(c), w, h, 0);
    rg2d_flush(RG2D_H(c));
    rg2d_prims(RG2D_H(c), RG2D_TRIFAN);
    rg2d_antialias(RG2D_H(c), 0);
    rg2d_rgbaq(RG2D_H(c), 0, 0, 0, 0x80);
    rg2d_xy16(RG2D_H(c), cx, cy, 0);
    rg2d_rgbaq(RG2D_H(c), 0xFF, 0xFF, 0xFF, 0x80);
    ang = 0.0f;
    ri = 0;
    while (ang < D_0047D804) {
        x = (s32)((f32)rv[ri] * Sinf_128fd0(ang));
        y = (s32)((f32)rv[ri] * Cosf_128d30(ang));
        rg2d_xy16(RG2D_H(c), x + cx, y + cy, 0);
        ri = (u8)!ri;
        ang += D_0047D84C;
    }
    rg2d_xy16(RG2D_H(c), cx, cy - rv[ri], 0);
    rg2d_flush(RG2D_H(c));
    rg2d_datest_on(RG2D_H(c), 1);
    rg2d_datest_mode(RG2D_H(c), 1);
    rg2d_prims(RG2D_H(c), RG2D_SPRITE);
    rg2d_rgbaq(RG2D_H(c), 0xFF, 0xFF, 0xFF, 0x80);
    rg2d_xy(RG2D_H(c), 0, 0, 0);
    rg2d_xy(RG2D_H(c), w, h, 0);
    rg2d_flush(RG2D_H(c));
    DrawListEndPrim_141a20(mgr);
    t = 1.0f - d / (f32)W;
    if (!(t <= 1.0f)) t = 1.0f;
    t *= t;
    a = D_0047D248 * t;
    DrawEnvPop_144800(mgr);
    DrawListAddEnv_1421d0(mgr);
    c = DrawListBeginPrim_141b00(mgr);
    rg2d_origin_mode(RG2D_H(c), 0);
    rg2d_ztest_on(RG2D_H(c), 0);
    rg2d_zwrite_mask(RG2D_H(c), 1);
    rg2d_ztest(RG2D_H(c), 0);
    rg2d_blend_on(RG2D_H(c), 0);
    rg2d_atest_on(RG2D_H(c), 0);
    rg2d_textured(RG2D_H(c), 0);
    rg2d_gouraud(RG2D_H(c), 1);
    rg2d_filter(RG2D_H(c), 1);
    rg2d_datest_on(RG2D_H(c), 0);
    rg2d_datest_mode(RG2D_H(c), 0);
    rg2d_textured(RG2D_H(c), 1);
    rg2d_blend_on(RG2D_H(c), 1);
    rg2d_blend_mode(RG2D_H(c), 2);
    rg2d_prims(RG2D_H(c), RG2D_SPRITE);
    rg2d_texture_node(RG2D_H(c), RG2D_H(*pb));
    rg2d_rgbaq(RG2D_H(c), (s32)cl[0], (s32)cl[1], (s32)cl[2], (s32)(cl[3] * a));
    rg2d_uv(RG2D_H(c), 0, 0);
    rg2d_xy(RG2D_H(c), 0, 0, 0);
    rg2d_uv(RG2D_H(c), w, h);
    rg2d_xy(RG2D_H(c), W + 8, H + 8, 0);
    rg2d_uv(RG2D_H(c), 0, 0);
    rg2d_xy(RG2D_H(c), -8, -8, 0);
    rg2d_uv(RG2D_H(c), w, h);
    rg2d_xy(RG2D_H(c), W, H, 0);
    rg2d_flush(RG2D_H(c));
    DrawListEndPrim_141a20(mgr);
    }
}
