/* rg-override: replaces game/src/main/gfx/CBlurDrawMaybe_1784e0.c sha256 ef9921cdf22aa4be87831be0d7ccadad05d481211e7879ea142a622094654c24
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_CBlurDrawMaybe_1784e0 1
#include "port/game_protos.h"
#line 1
#pragma divbyzerocheck on
#include "types.h"
#include "port/rg2d.h"

typedef rg_s128 s128;

typedef struct {
    s16 unk0;
    s16 w;
    s16 h;
} Img;

typedef struct {
    s16 unk0;
    s16 unk2;
    s16 unk4;
    u8 pad6[0x70 - 0x6];
} Info;

typedef struct {
    s32 x;
    s32 y;
    s32 w;
    s32 h;
} Rect;

typedef struct {
    s32 unk0;
    u8 pad4[4];
    u8 name0[0x20];
    u8 name1[0x20];
    u8 name2[0x20];
    s32 unk68;
} Obj;

typedef struct {
    u8 pad0[0x3BA0];
    s32 unk3BA0;
} Ctx;

typedef struct {
    f32 r;
    f32 g;
    f32 b;
    f32 a;
} Col;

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
/*rgp*/

void CBlurDrawMaybe_1784e0(Obj *arg0, Col *arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5)
{
    Info info __attribute__((aligned(16)));
    Col *col;
    Ctx *ctx;
    s32 d;
    Img *img;
    Img *spr;
    s32 iw;
    s32 ih;
    s32 cr;
    s32 cg;
    s32 H;
    s32 w;
    s32 h;
    s32 tbl;
    s32 cb;
    Rect r2 __attribute__((aligned(16)));
    Rect r1 __attribute__((aligned(16)));
    s32 W;
    s32 ca;

    if (arg0->unk0 == 0) {
        return;
    }
    if (arg0->unk68 != 0) {
        return;
    }
    col = arg1;
    ctx = ((Ctx *)GetDrawCtx_15de80());
    tbl = ctx->unk3BA0;
    img = ((Img *)NameTableFindByName_159fb0(tbl, arg0->name0, -1));
    if (img == NULL) {
        return;
    }
    iw = img->w;
    ih = img->h;
    NameTableNodeCtor_15ae50(&info);
    if (arg3 != 0) {
        spr = ((Img *)NameTableFindByName_159fb0(tbl, arg0->name1, -1));
    } else {
        spr = ((Img *)NameTableFindByName_159fb0(tbl, arg0->name2, -1));
    }
    if (spr == NULL) {
        return;
    }
    W = DrawEnvGetWidth_1451e0(ctx);
    H = DrawEnvGetHeight_1451d0(ctx);
    w = spr->w;
    h = spr->h;
    if (arg3 != 0) {
        arg4 = arg4 * w / W;
        arg5 = arg5 * h / H;
        col = arg1;
    }
    DrawListAddTexLoad_1418c0(ctx, spr->unk0, 1.0f);
    DrawEnvGetDispFbTexDesc_144a00(ctx, &info);
    r2.x = 0;
    r2.w = H;
    r2.y = 0;
    r1.x = 0;
    r2.h = W;
    r1.y = 0;
    r1.w = info.unk4;
    r1.h = info.unk2;
    if (arg3 == 0) {
        GfxBlitTexRectPixels_141710(ctx, &info, &r1, spr, &r2);
    }
    DrawEnvPush_144830(ctx);
    DrawEnvSetFrameFromDesc_144fe0(ctx, spr, 0);
    DrawListAddEnv_1421d0(ctx);
    d = ((s32)DrawListBeginPrim_141b00(ctx));
    rg2d_disable_tests(d);
    if (arg3 != 0) {
        rg2d_prims(d, RG2D_SPRITE);
        rg2d_rgbaq(d, 0x80, 0x80, 0x80, 0x80);
        rg2d_xy(d, 0, 0, 0);
        rg2d_xy(d, w, h, 0);
        rg2d_flush(d);
    }
    rg2d_frame_mask(d, 2);
    if (arg4 != 0 || arg5 != 0) {
        rg2d_textured(d, 0);
        rg2d_prims(d, RG2D_SPRITE);
        rg2d_rgbaq(d, 0x80, 0x80, 0x80, 0);
        rg2d_xy(d, 0, 0, 0);
        rg2d_xy(d, w, h, 0);
        rg2d_flush(d);
    }
    rg2d_textured(d, 1);
    rg2d_frame_mask(d, 2);
    rg2d_prims(d, RG2D_SPRITE);
    rg2d_texture_node(d, img);
    rg2d_rgbaq(d, 0x80, 0x80, 0x80, 0x80);
    rg2d_uv(d, 0, 0);
    rg2d_xy(d, arg4, arg5, 0);
    rg2d_uv(d, iw, ih);
    rg2d_xy(d, w + arg4, h + arg5, 0);
    rg2d_flush(d);
    DrawListEndPrim_141a20(ctx);
    DrawEnvPop_144800(ctx);
    DrawListAddEnv_1421d0(ctx);
    d = ((s32)DrawListBeginPrim_141b00(ctx));
    rg2d_ztest_on(RG2D_H(d), 0);
    rg2d_zwrite_mask(d, 1);
    rg2d_ztest(d, 0);
    rg2d_textured(d, 1);
    rg2d_blend_on(d, 1);
    rg2d_atest_on(d, 0);
    rg2d_blend_mode(d, arg2);
    rg2d_frame_mask(d, 1);
    cr = 128.0f * col->r;
    cg = 128.0f * col->g;
    cb = 128.0f * col->b;
    ca = 64.0f * col->a;
    rg2d_prims(d, RG2D_SPRITE);
    rg2d_texture_node(d, spr);
    rg2d_rgbaq(d, cr, cg, cb, ca);
    rg2d_uv(d, 0, 0);
    rg2d_xy16(d, -0x10 - arg4 * 0x10, -0x20 - arg5 * 0x10, 0);
    rg2d_uv(d, w, h);
    rg2d_xy16(d, (W - arg4) * 0x10 - 0x10, (H - arg5) * 0x10 - 0x20, 0);
    rg2d_flush(d);
    DrawListEndPrim_141a20(ctx);
}
