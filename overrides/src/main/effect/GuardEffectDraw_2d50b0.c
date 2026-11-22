/* rg-override: replaces game/src/main/effect/GuardEffectDraw_2d50b0.c sha256 eae6e91831afb580ad99aa4e514c9ee9c6f16e5d5a380aee3c286e1a05d22b53
 * why: emufinal lane world2d: GsPkt builder calls rewritten on the native 2D API rg2d (contract C1) */
/* rgp:protos */
#define RGP_SELF_GuardEffectDraw_2d50b0 1
#include "port/game_protos.h"
#line 1
/* PARK 1/3: RIGHT LENGTH (107w), 26 bad. */
#include "types.h"
#include "port/rg2d.h"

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

void GuardEffectDraw_2d50b0(u8 *arg0) {
    f32 sp80[4] __attribute__((aligned(16)));
    f32 sp70[4] __attribute__((aligned(16)));
    f32 sp60[4] __attribute__((aligned(16)));
    f32 sp50[4] __attribute__((aligned(16)));
    s32 temp_2;
    f32 temp_f12;
    s32 temp_2_2;
    u8 *var_17;
    s32 var_16;

    if (*(s32 *)(arg0 + 0x334) != 0) {
        temp_2 = GetDrawCtx_15de80();
        temp_2_2 = ((s32)DrawListBeginPrim_141b00(temp_2));
        rg2d_origin_mode(temp_2_2, 1);
        rg2d_textured(temp_2_2, 0);
        rg2d_blend_on(temp_2_2, 1);
        rg2d_blend_mode(temp_2_2, 2);
        rg2d_atest_on(temp_2_2, 1);
        rg2d_gouraud(temp_2_2, 1);
        rg2d_filter(temp_2_2, 1);
        rg2d_zwrite_mask(temp_2_2, 1);
        rg2d_ztest_on(RG2D_H(temp_2_2), 1);
        var_17 = arg0 + 0x20;
        var_16 = 0;
        do {
            if (!(*(f32 *)(var_17 + 0x20) <= 0.0f)) {
                temp_f12 = *(f32 *)(var_17 + 0x24);
                if (!(temp_f12 <= 0.0f)) {
                    sceVu0ScaleVector(sp50, var_17 + 0x10, temp_f12);
                    sceVu0AddVector(sp60, var_17, sp50);
                    if ((ProjectToScreen_15d340(sp80, var_17) != 0) && (ProjectToScreen_15d340(sp70, sp60) != 0)) {
                        rg2d_prims(temp_2_2, RG2D_LINE);
                        rg2d_rgbaq(temp_2_2, 0x80, 0x80, 0x80, 0x60);
                        rg2d_xy_vi(temp_2_2, (const int32_t *)(sp80));
                        rg2d_rgbaq(temp_2_2, 0xFA, 0xE6, 0, 0xB4);
                        rg2d_xy_vi(temp_2_2, (const int32_t *)(sp70));
                        rg2d_flush(temp_2_2);
                    }
                }
            }
            var_16 += 1;
            var_17 += 0x30;
        } while (var_16 < 0x10);
        DrawListEndPrim_141a20(temp_2);
    }
}
