/* rg-override: replaces game/src/main/effect/BladeLineDraw_2d5c40.c sha256 5e2719875025f49effcdb21aa21f0d112a8b275cb2546d5b62b15a6a6a225e6e
 * why: emufinal lane world2d: GsPkt builder calls rewritten on the native 2D API rg2d (contract C1) */
/* rgp:protos */
#define RGP_SELF_BladeLineDraw_2d5c40 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

/* stack locals are allocated in REVERSE declaration order (last declared
   gets the lowest address): vv @0x130, tmp @0x120, items @0x60. */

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

void BladeLineDraw_2d5c40(void *p)
{
    f32 vv[2][4] __attribute__((aligned(16)));
    f32 tmp[4] __attribute__((aligned(16)));
    u8 items[2][96] __attribute__((aligned(16)));
    u8 *q;
    void *ctx;
    void *dl;
    s32 i;
    u8 *it;

    q = (u8 *)p;
    if (*(s32 *)q != 0) {
        ctx = GetDrawCtx_15de80();
        dl = DrawListBeginPrim_141b00(ctx);
        DrawListAddTexLoad_1418c0(ctx, *(s16 *)(q + 0x44), 1.0f);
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
        sceVu0ScaleVector(tmp, (f32 *)(q + 0x20),
                          (*(f32 *)(q + 0x30) / 2.0f) * *(f32 *)(q + 0x34));
        sceVu0AddVector(vv[0], (f32 *)(q + 0x10), tmp);
        sceVu0SubVector(vv[1], (f32 *)(q + 0x10), tmp);
        vv[1][3] = 1.0f;
        vv[0][3] = 1.0f;
        for (i = 0; i < 2; i++) {
            it = items[i];
            sceVu0CopyVector(it, vv[i]);
            *(f32 *)(it + 0x50) = 2.5f;
            *(f32 *)(it + 0x30) = 63.0f * (f32)i;
            *(s32 *)(it + 0x34) = 0;
            *(f32 *)(it + 0x38) = 1.0f;
            *(f32 *)(it + 0x40) = 63.0f * (f32)i;
            *(f32 *)(it + 0x44) = 63.0f;
            *(f32 *)(it + 0x48) = 1.0f;
        }
        TrailRibbonSetNodes_32c750(q + 0x50, items, 2);
        TrailRibbonSetColor_32c730(q + 0x50, 128.0f, 128.0f, 128.0f,
                     128.0f * *(f32 *)(q + 0x38));
        TrailRibbonDraw_32c370(q + 0x50, dl, *(s32 *)(q + 0x40), 2.0f);
        DrawListEndPrim_141a20(ctx);
    }
}
