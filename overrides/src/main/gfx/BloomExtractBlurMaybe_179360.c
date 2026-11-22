/* rg-override: replaces game/src/main/gfx/BloomExtractBlurMaybe_179360.c sha256 2482c02f1004e3df04c897cdd1e8e8a41d4102721764b391fbcf332b2fa1fb1f
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_BloomExtractBlurMaybe_179360 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef struct Alpha {
    u8 a : 2;
    u8 b : 2;
    u8 c : 2;
    u8 d : 2;
    u8 pad1[3];
    u8 fix;
} Alpha;

typedef struct Tex {
    u8 pad0[0x70];
} Tex;

typedef struct Rect {
    s32 a, b, c, d;
} Rect;

typedef struct Reg {
    __extension__ unsigned int lo : 32;
    unsigned int  : 0, hi : 32;
} __attribute__((aligned(8))) Reg;

typedef struct Frm {
    u8 pad0[0x80];
    Reg f80;
} Frm;

typedef struct Ctx {
    u8 pad0[0x270];
    Frm *f270;
} Ctx;

typedef struct Obj {
    s32 x0;
    s32 x4;
    u8 pad8[8];
    f32 x10;
    f32 x14;
    f32 x18;
    f32 x1C;
    f32 x20;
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

#define ZERO(d, n) { u8 *p_ = (u8 *)(d); u32 n_ = (n); if (p_) while (n_) { *p_ = 0; n_--; p_++; } }

void BloomExtractBlurMaybe_179360(Obj *a) {
    s32 pair[2];
    __attribute__((aligned(16))) unsigned char rgp_blk1[sizeof(union { char m0[0x0 + sizeof(Alpha)]; char m1[0x8]; })];
    Tex tex __attribute__((aligned(16)));
    Rect rc0 __attribute__((aligned(16)));
    Rect rc1 __attribute__((aligned(16)));
    Ctx *r;
    s32 d;
    s32 v;
    s32 j;
    s32 k;

    if (a->x0 == 0 || a->x4 == 0) {
        return;
    }
    ZERO(pair, 8);
    pair[0] = a->x0;
    pair[1] = a->x4;
    r = ((Ctx *)GetDrawCtx_15de80());
    r->f270->f80.hi = 0;
    NameTableNodeCtor_15ae50(&tex);
    DrawEnvGetFrameTexDesc_144cc0(r, &tex);
    DrawEnvGetFrameRect_145040(r, &rc0);
    DrawEnvPush_144830(r);
    DrawEnvSetFrameFromDesc_144fe0(r, pair[0], 0);
    DrawListAddEnv_1421d0(r);
    DrawEnvGetFrameRect_145040(r, &rc1);
    d = ((s32)DrawListBeginPrim_141b00(r));
    rg2d_origin_mode(d, 0);
    rg2d_ztest_on(RG2D_H(d), 0);
    rg2d_zwrite_mask(d, 1);
    rg2d_ztest(d, 0);
    rg2d_blend_on(d, 0);
    rg2d_atest_on(d, 0);
    rg2d_textured(d, 0);
    rg2d_prims(d, RG2D_SPRITE);
    rg2d_rgbaq(d, 0, 0, 0, 0);
    rg2d_xy(d, rc1.b, rc1.a, 0);
    rg2d_xy(d, rc1.d, rc1.c, 0);
    rg2d_flush(d);
    rg2d_textured(d, 1);
    rg2d_atest_on(d, 1);
    rg2d_atest(d, 2, 0x80);
    rg2d_filter(d, 0);
    rg2d_prims(d, RG2D_SPRITE);
    rg2d_rgbaq(d, 0, 0, 0, 0x80);
    rg2d_texture_node(d, &tex);
    rg2d_uv(d, rc0.b, rc0.a);
    rg2d_xy16(d, rc1.b * 16 - 8, rc1.a * 16 - 8, 0);
    rg2d_uv(d, rc0.d, rc0.c);
    rg2d_xy16(d, rc1.d * 16 - 8, rc1.c * 16 - 8, 0);
    rg2d_flush(d);
    rg2d_textured(d, 0);
    rg2d_atest_on(d, 0);
    rg2d_blend_on(d, 1);
    (*(Alpha *)(rgp_blk1 + 0x0)).a = 0;
    (*(Alpha *)(rgp_blk1 + 0x0)).fix = 0;
    (*(Alpha *)(rgp_blk1 + 0x0)).b = 2;
    (*(Alpha *)(rgp_blk1 + 0x0)).c = 1;
    (*(Alpha *)(rgp_blk1 + 0x0)).d = 2;
    rg2d_blend_data(d, &(*(Alpha *)(rgp_blk1 + 0x0)));
    rg2d_prims(d, RG2D_SPRITE);
    rg2d_rgbaq(d, 0x80, 0x80, 0x80, 0x80);
    rg2d_xy(d, rc1.b, rc1.a, 0);
    rg2d_xy(d, rc1.d, rc1.c, 0);
    rg2d_flush(d);
    DrawListEndPrim_141a20(r);
    v = 16.0f * a->x20;
    {
    s32 ox[4] __attribute__((aligned(16))) = {0};
    ox[0] = v;
    ox[1] = v;
    ox[2] = -v;
    ox[3] = -v;
    {
    s32 oy[4] __attribute__((aligned(16))) = {0};
    oy[0] = v;
    oy[2] = v;
    oy[1] = -v;
    oy[3] = -v;
    for (j = 0; j < 2; j++) {
        DrawEnvSetFrameFromDesc_144fe0(r, pair[1 - j], 0);
        DrawListAddEnv_1421d0(r);
        DrawEnvGetFrameRect_145040(r, &rc1);
        d = ((s32)DrawListBeginPrim_141b00(r));
        rg2d_origin_mode(d, 0);
        rg2d_ztest_on(RG2D_H(d), 0);
        rg2d_zwrite_mask(d, 1);
        rg2d_ztest(d, 0);
        rg2d_blend_on(d, 0);
        rg2d_atest_on(d, 0);
        rg2d_textured(d, 0);
        rg2d_prims(d, RG2D_SPRITE);
        rg2d_rgbaq(d, 0, 0, 0, 0);
        rg2d_xy(d, rc1.b, rc1.a, 0);
        rg2d_xy(d, rc1.d, rc1.c, 0);
        rg2d_flush(d);
        rg2d_textured(d, 1);
        rg2d_blend_on(d, 1);
        rg2d_blend_mode(d, 9);
        for (k = 0; k < 4; k++) {
            rg2d_prims(d, RG2D_SPRITE);
            rg2d_rgbaq(d, 0x40, 0x40, 0x40, 0x80);
            rg2d_texture_node(d, (void *)pair[j]);
            rg2d_uv(d, rc1.b, rc1.a);
            rg2d_xy16(d, rc1.b * 16 - 12 + ox[k], rc1.a * 16 - 12 + oy[k], 0);
            rg2d_uv(d, rc1.d, rc1.c);
            rg2d_xy16(d, rc1.d * 16 - 12 + ox[k], rc1.c * 16 - 12 + oy[k], 0);
            rg2d_flush(d);
        }
        DrawListEndPrim_141a20(r);
    }
    DrawEnvPop_144800(r);
    DrawListAddEnv_1421d0(r);
    d = ((s32)DrawListBeginPrim_141b00(r));
    rg2d_origin_mode(d, 0);
    rg2d_ztest_on(RG2D_H(d), 0);
    rg2d_zwrite_mask(d, 1);
    rg2d_ztest(d, 0);
    rg2d_blend_on(d, 0);
    rg2d_atest_on(d, 0);
    rg2d_textured(d, 0);
    rg2d_textured(d, 1);
    rg2d_blend_on(d, 1);
    rg2d_blend_mode(d, 9);
    rg2d_frame_mask(d, 1);
    rg2d_prims(d, RG2D_SPRITE);
    rg2d_texture_node(d, (void *)pair[0]);
    rg2d_rgbaq(d, (s32)(64.0f * a->x10), (s32)(64.0f * a->x14), (s32)(64.0f * a->x18), (s32)(128.0f * a->x1C));
    rg2d_uv(d, rc1.b, rc1.a);
    rg2d_xy(d, rc0.b, rc0.a, 0);
    rg2d_uv(d, rc1.d, rc1.c);
    rg2d_xy(d, rc0.d, rc0.c, 0);
    rg2d_flush(d);
    DrawListEndPrim_141a20(r);
    }
    }
}
