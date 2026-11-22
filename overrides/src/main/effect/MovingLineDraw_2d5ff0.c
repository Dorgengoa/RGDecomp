/* rg-override: replaces game/src/main/effect/MovingLineDraw_2d5ff0.c sha256 e90481aa8ff3e9f4b3a6c079afe98c351c7b33c112510002dd9cc491947d6561
 * why: emufinal lane world2d: GsPkt builder calls rewritten on the native 2D API rg2d (contract C1) */
/* rgp:protos */
#define RGP_SELF_MovingLineDraw_2d5ff0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

/* 0x16D0 frame: items[51][96] @0x80 and vv[51][4] @0x13A0 -- the stride
   and the two base offsets pin the counts.  Last-declared local gets the
   lowest address, so vv is declared first. */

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

void MovingLineDraw_2d5ff0(void *p)
{
    f32 vv[51][4] __attribute__((aligned(16)));
    u8 items[51][96] __attribute__((aligned(16)));
    u8 *q;
    void *ctx;
    void *dl;
    s32 cnt;
    s32 i;
    u8 *it;
    f32 step;
    f32 y;

    q = (u8 *)p;
    if (*(s16 *)(q + 0x120) != 0) {
        if (*(s32 *)(q + 0x12C) >= 2) {
            ctx = GetDrawCtx_15de80();
            dl = DrawListBeginPrim_141b00(ctx);
            DrawListAddTexLoad_1418c0(ctx, *(s16 *)(q + 0x144), 1.0f);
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
            cnt = SplineSampleCatmullRom_2d77c0(vv[0], q, *(s32 *)(q + 0x12C), 3, 0,
                               *(s32 *)(q + 0x12C));
            step = *(f32 *)(q + 0x13C) / (f32)cnt;
            y = (*(f32 *)(q + 0x134) + *(f32 *)(q + 0x13C)) - 1.0f;
            for (i = 0; i < cnt; i++) {
                it = items[i];
                sceVu0CopyVector(it, vv[i]);
                *(f32 *)(it + 0x50) = *(f32 *)(q + 0x124);
                *(f32 *)(it + 0x30) = *(f32 *)(q + 0x130);
                *(f32 *)(it + 0x34) = y;
                *(f32 *)(it + 0x38) = 1.0f;
                *(f32 *)(it + 0x40) =
                    (*(f32 *)(q + 0x130) + *(f32 *)(q + 0x138)) - 1.0f;
                *(f32 *)(it + 0x44) = y;
                y -= step;
                *(f32 *)(it + 0x48) = 1.0f;
            }
            TrailRibbonSetNodes_32c750(q + 0x100, items, cnt);
            TrailRibbonSetColor_32c730(q + 0x100, 128.0f, 128.0f, 128.0f, 96.0f);
            TrailRibbonDraw_32c370(q + 0x100, dl, *(s32 *)(q + 0x140), 0.0f);
            DrawListEndPrim_141a20(ctx);
        }
    }
}
