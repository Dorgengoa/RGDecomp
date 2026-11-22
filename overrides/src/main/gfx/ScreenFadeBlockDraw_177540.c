/* rg-override: replaces game/src/main/gfx/ScreenFadeBlockDraw_177540.c sha256 374f8a6decf818d1ec0255060ed0dc335e5cecb53a036cf5caaf8999125da5e5
 * why: emufinal lanes api2d + fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py); the raw session (GsPktOpen .. FinalizeTags .. Commit) by hand: rg2d_raw_open / rg2d_raw_end_block / rg2d_raw_commit */
/* rgp:protos */
#define RGP_SELF_ScreenFadeBlockDraw_177540 1
#define RGP_SELF_lerp 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"
#pragma opt_propagation off

typedef struct {
    s16 id;
    s16 w;
    s16 h;
    u8 pad[0x36];
    u8 lo : 2;
    u8 f : 1;
    u8 hi : 5;
    u8 pad2[0x33];
} Tex;

typedef struct {
    f32 r, g, b, a;
    s32 m10;
    s32 pad14[3];
    s32 m20;
    s32 m24;
    f32 m28;
    Tex *tex;
    s32 m30;
    s32 m34;
    s32 m38;
    f32 m3C;
    f32 m40;
    f32 m44;
} Obj;

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

static inline f32 lerp(f32 a, f32 b, f32 t)
{
    return a + t * (b - a);
}

void ScreenFadeBlockDraw_177540(Obj *arg0)
{
    Tex tex __attribute__((aligned(16)));
    s32 ctx;
    s32 pk;
    s32 n;
    f32 w;
    f32 h;
    f32 c;
    f32 t;
    f32 x1;
    f32 x2;
    f32 y1;
    f32 y2;
    f32 b;
    Tex *tp;

    ctx = GetDrawCtx_15de80();
    if (!(arg0->a <= 0.0f)) {
        pk = ((s32)DrawListBeginPrim_141b00(ctx));
        rg2d_ztest_on(RG2D_H(pk), 0);
        rg2d_atest_on(pk, 0);
        rg2d_blend_on(pk, 1);
        rg2d_blend_mode(pk, 1);
        rg2d_zwrite_mask(pk, 1);
        if (arg0->m24 != 0) {
            tp = arg0->tex;
            if (tp != 0) {
                tp->f = 0;
                GetDrawCtxNameTable_15de40();
                DrawListAddTexLoad_1418c0(ctx, arg0->tex->id, 1.0f);
                rg2d_textured(pk, 1);
                if (arg0->m20 == 1) {
                    rg2d_raw_open(pk);
                    rg2d_prim_type(pk, 6);
                    rg2d_texture_node(pk, arg0->tex);
                    rg2d_texa(pk, 0x80, 1, 0x80);
                    rg2d_rgbaq(pk, 0x80, 0x80, 0x80, 0x80);
                    rg2d_raw_end_block(pk);
                    DrawEnvGetWidth_1451e0(ctx);
                    if (arg0->m10 > 0) {
                        ScreenFadeBlockDrawWipeStrips_177a70(pk, 0, (s32)((arg0->a / 128.0f) * (f32)DrawEnvGetWidth_1451e0(ctx)), 0);
                    } else {
                        n = (s32)((arg0->a / 128.0f) * (f32)DrawEnvGetWidth_1451e0(ctx));
                        ScreenFadeBlockDrawWipeStrips_177a70(pk, n, DrawEnvGetWidth_1451e0(ctx), 1);
                    }
                    rg2d_raw_commit(pk);
                } else {
                    rg2d_raw_open(pk);
                    rg2d_prim_type(pk, 6);
                    rg2d_texture_node(pk, arg0->tex);
                    rg2d_texa(pk, 0x80, 1, 0x80);
                    rg2d_rgbaq(pk, (s32)arg0->r, (s32)arg0->g, (s32)arg0->b, (s32)(arg0->a * arg0->m28));
                    rg2d_raw_end_block(pk);
                    GsPktTileScreenSprites_177cf0(pk);
                    rg2d_raw_commit(pk);
                }
            }
        } else {
            rg2d_textured(pk, 0);
            rg2d_raw_open(pk);
            rg2d_prim_type(pk, 6);
            rg2d_rgbaq(pk, (s32)arg0->r, (s32)arg0->g, (s32)arg0->b, (s32)arg0->a);
            rg2d_raw_end_block(pk);
            GsPktTileScreenSprites_177cf0(pk);
            rg2d_raw_commit(pk);
            if (!(arg0->a < 128.0f)) {
                DrawEnvSetClearColorRgba_15ca10(arg0->r, arg0->g, arg0->b, 128.0f);
            }
        }
        DrawListEndPrim_141a20(ctx);
    }
    if (arg0->m30 != 0) {
        pk = ((s32)DrawListBeginPrim_141b00(ctx));
        NameTableNodeCtor_15ae50(&tex);
        DrawEnvGetDispFbTexDesc_144a00(ctx, &tex);
        tex.f = 0;
        rg2d_textured(pk, 1);
        rg2d_blend_on(pk, 1);
        rg2d_blend_mode(pk, 1);
        rg2d_ztest_on(RG2D_H(pk), 0);
        rg2d_zwrite_mask(pk, 1);
        rg2d_prims(pk, RG2D_SPRITE);
        rg2d_texa(pk, 0x80, 0, 0x80);
        rg2d_texture_node(pk, &tex);
        rg2d_rgbaq(pk, 0x80, 0x80, 0x80, arg0->m30);
        w = (f32)DrawEnvGetWidth_1451e0(ctx);
        h = (f32)DrawEnvGetHeight_1451d0(ctx);
        t = arg0->m3C;
        c = arg0->m40;
        x1 = (f32)arg0->m34 + lerp(c, 0.0f, t);
        x2 = (f32)arg0->m34 + lerp(c, w, t);
        c = arg0->m44;
        y1 = (f32)arg0->m38 + lerp(c, 0.0f, t);
        y2 = (f32)arg0->m38 + lerp(c, h, t);
        rg2d_uv(pk, 0, 0);
        rg2d_xyf(pk, x1, y1, 0.0f);
        rg2d_uv(pk, tex.w, tex.h);
        rg2d_xyf(pk, x2, y2, 0.0f);
        rg2d_flush(pk);
        DrawListEndPrim_141a20(ctx);
    }
}
