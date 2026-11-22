/* rg-override: replaces game/src/main/gfx/ScreenColorFilterMaybe_179c60.c sha256 6425ce5d3509f392c4aeac7ccb8bc54a00eae90ebfbab85f8531901c8f4623fc
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_ScreenColorFilterMaybe_179c60 1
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
    u8 pad0[0x38];
    __extension__ unsigned short tbp : 14;
    unsigned short tbph : 2;
    unsigned short  : 0, g0 : 4;
    unsigned short g4 : 6;
    unsigned short g10 : 6;
    u8 pad3C[4];
    u16 f0 : 5;
    u16 f5 : 1;
    u16 f6 : 3;
    u16 f9 : 7;
    u8 pad42[0x70 - 0x42];
} __attribute__((aligned(2))) Tex;

typedef struct TexA {
    u8 pad0[0x38];
    u16 tbp : 14;
    u16 tbph : 2;
    u16 g0 : 4;
    u16 g4 : 6;
    u16 g10 : 6;
    u8 pad3C[0x68 - 0x3C];
} TexA;

typedef struct Rect {
    s32 x, y, h, w;
} Rect;

typedef struct Ctx {
    u8 pad0[4];
} Ctx;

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
extern u8 D_00459618[];

void ScreenColorFilterMaybe_179c60(s32 r, s32 g, s32 b)
{
    __attribute__((aligned(16))) unsigned char rgp_blk1[sizeof(union { char m0[0x8 + sizeof(Alpha)]; char m1[0x10]; })];
    TexA ta __attribute__((aligned(16)));
    Tex tb __attribute__((aligned(16)));
    Rect rc __attribute__((aligned(16)));
    Tex tc __attribute__((aligned(16)));
    Ctx *ctx;
    s32 d;
    s32 i;
    s32 j;
    s32 d2;
    s32 hh;
    s32 h2;
    s32 v2;
    s32 wd;

    ctx = ((Ctx *)GetDrawCtx_15de80());
    NameTableNodeCtor_15ae50((Tex *)&ta);
    NameTableNodeCtor_15ae50(&tb);
    DrawEnvGetFrameRect_145040(ctx, &rc);
    DrawEnvGetFrameTexDesc_144cc0(ctx, &tb);
    ta.g4 = 0x3A;
    NameTableNodeCtor_15ae50(&tc);
    tc.f5 = 0;
    tc.f6 = 0;
    NameTableNodeSetImage_15a640(&tc, 0, D_00459618, 0, rc.w - rc.y, (rc.h - rc.x) << 1, 0x10, 0, 0, (int)(0));
    tc.tbp = tb.tbp;
    DrawEnvPush_144830(ctx);
    DrawEnvSetFrameFromDesc_144fe0(ctx, &tc, 0);
    DrawListAddEnv_1421d0(ctx);
    d = ((s32)DrawListBeginPrim_141b00(ctx));
    rg2d_origin_mode(d, 0);
    rg2d_ztest_on(RG2D_H(d), 0);
    rg2d_zwrite_mask(d, 1);
    rg2d_ztest(d, 0);
    rg2d_blend_on(d, 0);
    rg2d_atest_on(d, 0);
    rg2d_textured(d, 0);
    rg2d_textured(d, 1);
    rg2d_prims(d, RG2D_SPRITE);
    rg2d_texa(d, 0x0, 0, 0x80);
    rg2d_texture_node(d, &tc);
    rg2d_rgbaq(d, 0x80, 0x80, 0x80, 0x80);
    wd = rc.w - rc.y;
    hh = rc.h - rc.x;
    h2 = hh << 1;
    v2 = (hh << 5) + 9;
    for (i = 0; i < wd; i += 16) {
        rg2d_uv16(d, (i << 4) + 8, 8);
        rg2d_xy(d, i + 8, 0, 0);
        rg2d_uv16(d, ((i + 8) << 4) + 8, v2);
        rg2d_xy(d, i + 16, h2, 0);
    }
    rg2d_flush(d);
    DrawListEndPrim_141a20(ctx);
    DrawEnvPop_144800(ctx);
    DrawListAddEnv_1421d0(ctx);
    (*(Alpha *)(rgp_blk1 + 0x8)).a = 0;
    (*(Alpha *)(rgp_blk1 + 0x8)).fix = 0;
    (*(Alpha *)(rgp_blk1 + 0x8)).b = 2;
    (*(Alpha *)(rgp_blk1 + 0x8)).c = 1;
    (*(Alpha *)(rgp_blk1 + 0x8)).d = 2;
    d2 = ((s32)DrawListBeginPrim_141b00(ctx));
    rg2d_origin_mode(d2, 0);
    rg2d_ztest_on(RG2D_H(d2), 0);
    rg2d_zwrite_mask(d2, 1);
    rg2d_ztest(d2, 0);
    rg2d_blend_on(d2, 0);
    rg2d_atest_on(d2, 0);
    rg2d_textured(d2, 0);
    rg2d_ztest_on(RG2D_H(d2), 0);
    rg2d_blend_on(d2, 1);
    rg2d_blend_data(d2, &(*(Alpha *)(rgp_blk1 + 0x8)));
    rg2d_textured(d2, 0);
    rg2d_prims(d2, RG2D_SPRITE);
    rg2d_rgbaq(d2, r, g, b, 0x80);
    for (j = 0; j < rc.w - rc.y; j += 32) {
        rg2d_uv(d2, j, 0);
        rg2d_xy(d2, j, 0, 0);
        rg2d_uv(d2, j + 32, rc.h - rc.x);
        rg2d_xy(d2, j + 32, rc.h - rc.x, 0);
    }
    rg2d_flush(d2);
    DrawListEndPrim_141a20(ctx);
}
