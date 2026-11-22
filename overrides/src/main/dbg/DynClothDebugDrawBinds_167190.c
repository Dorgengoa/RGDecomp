/* rg-override: replaces game/src/main/dbg/DynClothDebugDrawBinds_167190.c sha256 a54b9642141f8659eea855b3b5a61186d63414bf2ee3f976d3f8d1d88a327764
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_DynClothDebugDrawBinds_167190 1
#include "port/game_protos.h"
#line 1
/* PARK (round 1): length 0x1CC vs retail 0x1BC, close. */
#include "types.h"
#include "port/rg2d.h"
#pragma opt_common_subs off

#define S16(p, o) (*(s16 *)((u8 *)(p) + (o)))
#define S32(p, o) (*(s32 *)((u8 *)(p) + (o)))
#define PTR(p, o) (*(void **)((u8 *)(p) + (o)))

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

void DynClothDebugDrawBinds_167190(void *arg0)
{
    u8 sp70[0x10] __attribute__((aligned(16)));
    u8 sp60[0x10] __attribute__((aligned(16)));
    s32 temp_2;
    s32 temp_2_2;
    s32 var_20;
    s32 var_20_2;
    void *temp_19;
    void *temp_19_2;

    temp_2 = GetDrawCtx_15de80();
    temp_2_2 = ((s32)DrawListBeginPrim_141b00(temp_2));
    rg2d_ztest_on(RG2D_H(temp_2_2), 0);
    rg2d_zwrite_mask(temp_2_2, 1);
    rg2d_textured(temp_2_2, 0);
    rg2d_origin_mode(temp_2_2, 1);
    var_20 = 0;
    while (var_20 < S32(arg0, 0xD4)) {
        rg2d_prims(temp_2_2, RG2D_LINE);
        temp_19 = (u8 *)PTR(arg0, 0xD8) + (var_20 * 0x10);
        rg2d_rgbaq(temp_2_2, 0x80, 0x64, 0x50, 0x40);
        ProjectToScreen_15d340(sp70, (u8 *)PTR(arg0, 0xA8) + (S32(temp_19, 0) * 0x10));
        rg2d_xy_vi(temp_2_2, (const int32_t *)(sp70));
        ProjectToScreen_15d340(sp70, (u8 *)PTR(arg0, 0xA8) + (S32(temp_19, 4) * 0x10));
        rg2d_xy_vi(temp_2_2, (const int32_t *)(sp70));
        rg2d_flush(temp_2_2);
        var_20 += 1;
    }
    var_20_2 = 0;
    while (var_20_2 < S32(arg0, 0xDC)) {
        rg2d_prims(temp_2_2, RG2D_LINE);
        temp_19_2 = (u8 *)PTR(arg0, 0xE0) + (var_20_2 << 5);
        rg2d_rgbaq(temp_2_2, 0x20, 0x3C, 0x1E, 0x40);
        ProjectToScreen_15d340(sp60, (u8 *)PTR(arg0, 0xA8) + (S32(temp_19_2, 0) * 0x10));
        rg2d_xy_vi(temp_2_2, (const int32_t *)(sp60));
        ProjectToScreen_15d340(sp60, (u8 *)PTR(arg0, 0xA8) + (S32(temp_19_2, 4) * 0x10));
        rg2d_xy_vi(temp_2_2, (const int32_t *)(sp60));
        rg2d_flush(temp_2_2);
        var_20_2 += 1;
    }
    DrawListEndPrim_141a20(temp_2);
}
