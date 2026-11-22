/* rg-override: replaces game/src/main/effect/StatusEffectHeadIconDraw_33cdf0.c sha256 dc23994b371937d39be95ea19b68a9013acab5a5b36218d03ad791abecd1a466
 * why: emufinal lane world2d: GsPkt builder calls rewritten on the native 2D API rg2d (contract C1) */
/* rgp:protos */
#define RGP_SELF_StatusEffectHeadIconDraw_33cdf0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef rg_u128 u128;

typedef struct V33cdf0 {
    f32 x, y, z, w;
} __attribute__((aligned(16))) V33cdf0;

extern f64 D_0047D190;
extern u8 D_00462628[];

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

void StatusEffectHeadIconDraw_33cdf0(void *p)
{
    V33cdf0 c __attribute__((aligned(16)));
    V33cdf0 b __attribute__((aligned(16)));
    V33cdf0 a __attribute__((aligned(16)));
    u8 *q;
    u8 *r;
    void *ctx;
    void *dl;
    void *h;

    q = (u8 *)p;
    r = (u8 *)ObjRecGetLiveObject_1c4a90(GetStaticScene_1c6c70(), *(s16 *)(q + 0x14));
    if (r == 0) {
        return;
    }
    *(u128 *)&c = *(u128 *)(r + 0x180);
    c.y += (f32)(5.0 + dpmul(D_0047D190, *(f32 *)(r + 0x4CC)));
    ctx = GetDrawCtx_15de80();
    dl = DrawListBeginPrim_141b00(ctx);
    rg2d_origin_mode(dl, 1);
    rg2d_textured(dl, 1);
    rg2d_blend_on(dl, 1);
    rg2d_blend_mode(dl, 1);
    rg2d_atest_on(dl, 1);
    rg2d_gouraud(dl, 0);
    rg2d_filter(dl, 1);
    rg2d_zwrite_mask(dl, 1);
    rg2d_ztest_on(RG2D_H(dl), 1);
    if (CameraProjectBillboardRect_15cde0(&b, &a, 6.0f, 6.0f, &c) != 0) {
        h = NameTableFindByName_159fb0(GetDrawCtxNameTable_15de40(), D_00462628, 0x2A6);
        rg2d_prims(dl, RG2D_SPRITE);
        rg2d_texture_node(dl, h);
        rg2d_uv(dl, 0x20, 0x40);
        rg2d_rgbaq(dl, 0x80, 0x80, 0x80, 0x80);
        rg2d_xy_vi(dl, (const int32_t *)(&b));
        rg2d_uv(dl, 0x3F, 0x5F);
        rg2d_rgbaq(dl, 0x80, 0x80, 0x80, 0x80);
        rg2d_xy_vi(dl, (const int32_t *)(&a));
        rg2d_flush(dl);
    }
    DrawListEndPrim_141a20(ctx);
}
