/* rg-override: replaces game/src/main/font/TextGridCellRectFill_208760.c sha256 a14baf901c208b9f4bd032df53051b9560c91a0c35fd912f03d0b4c135479162
 * why: emufinal lane api2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_TextGridCellRectFill_208760 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

void TextGridCellRectFill_208760(s32 arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s64 arg5, s64 arg6, s64 arg7, s32 arg_sp0) {
    s32 sp4C;
    s32 sp48;
    s32 sp44;
    s32 sp40;

    if (arg0 != 0 && TextGridCellRect_208650(&sp4C, &sp48, &sp44, &sp40, arg1, arg2, arg3, arg4, (int)(arg5), (int)(arg6), (int)(arg7)) != 0) {
        rg2d_prims(arg0, RG2D_SPRITE);
        rg2d_rgbaq_v(arg0, (const float *)(arg_sp0));
        rg2d_xyf(arg0, (f32)sp4C, (f32)sp48, 1.0f);
        rg2d_xyf(arg0, (f32)sp44, (f32)sp40, 1.0f);
        rg2d_flush(arg0);
    }
}
