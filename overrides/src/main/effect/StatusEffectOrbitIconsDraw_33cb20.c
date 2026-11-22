/* rg-override: replaces game/src/main/effect/StatusEffectOrbitIconsDraw_33cb20.c sha256 f87b46b006d21a8dd57648d59ad88973fc3d253b7bdb6db5f7ea3c6ad5d4715a
 * why: emufinal lane world2d: GsPkt builder calls rewritten on the native 2D API rg2d (contract C1) */
/* rgp:protos */
#define RGP_SELF_StatusEffectOrbitIconsDraw_33cb20 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef rg_u128 u128;

typedef struct {
    f32 x, y, z, w;
} V4 __attribute__((aligned(16)));

typedef struct {
    V4 r[4];
} M4;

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
extern f64 D_0047D190;
extern f32 D_0047D850;
extern f32 D_0047F630;
extern f32 D_0047F634;
extern f32 D_0047F638;
extern f32 D_0047F63C;
extern u8 D_00462628[];

void StatusEffectOrbitIconsDraw_33cb20(u8 *arg0)
{
    V4 pos __attribute__((aligned(16)));
    V4 v __attribute__((aligned(16)));
    V4 e __attribute__((aligned(16)));
    M4 m __attribute__((aligned(16)));
    V4 a __attribute__((aligned(16)));
    V4 b __attribute__((aligned(16)));
    u8 *c;
    s32 ctx;
    s32 pk;
    s32 tex;
    f32 r;
    s32 al;
    s32 i;
    f32 ang;

    c = ((u8 *)ObjRecGetLiveObject_1c4a90(((s32)GetStaticScene_1c6c70()), *(s16 *)(arg0 + 0x14)));
    if (c == 0) {
        return;
    }
    *(u128 *)&pos = *(u128 *)(c + 0x180);
    pos.y += (f32)(5.0 + dpmul(D_0047D190, (f64)*(f32 *)(c + 0x4CC)));
    if (*(s16 *)(arg0 + 0x12) == 0) {
        pos.y -= 5.0f;
    }
    ctx = GetDrawCtx_15de80();
    pk = ((s32)DrawListBeginPrim_141b00(ctx));
    tex = ((s32)NameTableFindByName_159fb0(GetDrawCtxNameTable_15de40(), D_00462628, 0x2A6));
    rg2d_origin_mode(pk, 1);
    rg2d_textured(pk, 1);
    rg2d_blend_on(pk, 1);
    rg2d_blend_mode(pk, 1);
    rg2d_atest_on(pk, 1);
    rg2d_gouraud(pk, 0);
    rg2d_filter(pk, 1);
    rg2d_zwrite_mask(pk, 1);
    rg2d_ztest_on(RG2D_H(pk), 1);
    r = 5.0f;
    al = 0x40;
    if (*(s16 *)(arg0 + 0x12) == 3) {
        r = 4.0f;
        al = 0;
    }
    v.x = D_0047F630;
    v.y = D_0047F634;
    v.z = D_0047F638;
    v.w = D_0047F63C;
    ang = *(f32 *)(arg0 + 0x90);
    for (i = 0; i < 3; i++) {
        MtxRotY_13ce20(&m, ang);
        ang += D_0047D850;
        MtxMulVec4_10a8c0(&e, &m, &v);
        VecScale_13be00(&e, &e, 5.0f);
        sceVu0AddVector(&e, &e, &pos);
        if (CameraProjectBillboardRect_15cde0(&a, &b, r, r, &e) != 0) {
            rg2d_prims(pk, RG2D_SPRITE);
            rg2d_texture_node(pk, tex);
            rg2d_uv(pk, 0x40, al);
            rg2d_rgbaq(pk, 0x80, 0x80, 0x80, 0x80);
            rg2d_xy_vi(pk, (const int32_t *)(&a));
            rg2d_uv(pk, 0x7F, al + 0x3F);
            rg2d_rgbaq(pk, 0x80, 0x80, 0x80, 0x80);
            rg2d_xy_vi(pk, (const int32_t *)(&b));
            rg2d_flush(pk);
        }
    }
    DrawListEndPrim_141a20(ctx);
}
