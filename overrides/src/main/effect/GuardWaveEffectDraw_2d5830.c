/* rg-override: replaces game/src/main/effect/GuardWaveEffectDraw_2d5830.c sha256 cab47df5afd97e8ffaafdec2ad71ff97dfde2597cadb23d6eb769ff191672322
 * why: emufinal lane world2d: GsPkt builder calls rewritten on the native 2D API rg2d (contract C1) */
/* rgp:protos */
#define RGP_SELF_GuardWaveEffectDraw_2d5830 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

extern f32 D_0047D354;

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

void GuardWaveEffectDraw_2d5830(void *p)
{
    s32 a[4] __attribute__((aligned(16)));
    s32 b[4] __attribute__((aligned(16)));
    u8 *q;
    void *ctx;
    void *dl;
    s32 i;
    u8 *r;
    u8 *s;
    f32 t;
    f32 u;
    s32 c;

    q = (u8 *)p;
    if (*(s32 *)q == 0) {
        return;
    }
    ctx = GetDrawCtx_15de80();
    dl = DrawListBeginPrim_141b00(ctx);
    DrawListAddTexLoad_1418c0(ctx, *(s32 *)(q + 0x3C), 1.0f);
    rg2d_origin_mode(dl, 1);
    rg2d_textured(dl, 1);
    rg2d_blend_on(dl, 1);
    rg2d_blend_mode(dl, 2);
    rg2d_atest_on(dl, 1);
    rg2d_gouraud(dl, 0);
    rg2d_filter(dl, 1);
    rg2d_zwrite_mask(dl, 1);
    rg2d_ztest_on(RG2D_H(dl), 1);
    rg2d_use_uv(dl, 1);
    for (i = 0; i < 2; i++) {
        r = q + i * 2;
        if (*(s16 *)(r + 0x34) == 0) {
            continue;
        }
        if (*(s16 *)(r + 0x30) > 0) {
            continue;
        }
        s = q + i * 4;
        t = D_0047D354 * (128.0f * *(f32 *)(s + 0x28));
        u = *(f32 *)(q + 0x38) * *(f32 *)(s + 0x20);
        if (CameraProjectBillboardRect_15cde0(a, b, u, u, q + 0x10) == 0) {
            continue;
        }
        rg2d_prims(dl, RG2D_TRISTRIP);
        rg2d_texture_node(dl, *(void **)(q + 0x44));
        rg2d_uv(dl, 0, 0);
        c = (s32)t;
        rg2d_rgbaq(dl, 0x48, 0x48, 0xA0, c);
        rg2d_xy16(dl, a[0], a[1], a[2]);
        rg2d_uv(dl, 0x7F, 0);
        rg2d_rgbaq(dl, 0x48, 0x48, 0xA0, c);
        rg2d_xy16(dl, b[0], a[1], a[2]);
        rg2d_uv(dl, 0, 0x7F);
        rg2d_rgbaq(dl, 0x48, 0x48, 0xA0, c);
        rg2d_xy16(dl, a[0], b[1], a[2]);
        rg2d_uv(dl, 0x7F, 0x7F);
        rg2d_rgbaq(dl, 0x48, 0x48, 0xA0, c);
        rg2d_xy16(dl, b[0], b[1], a[2]);
        rg2d_flush(dl);
    }
    DrawListEndPrim_141a20(ctx);
}
