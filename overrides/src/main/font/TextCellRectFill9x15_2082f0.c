/* rg-override: replaces game/src/main/font/TextCellRectFill9x15_2082f0.c sha256 2aa39a6f3396108b81ec0443a16072a3ec8a3ff4473a59e6db72dd54a65ed7c2
 * why: emufinal lane api2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_TextCellRectFill9x15_2082f0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

void TextCellRectFill9x15_2082f0(void *o, s32 a1, s32 a2, s32 a3, s32 a4, s32 a5, s32 a6,
                  s32 a7, s32 a8)
{
    if (o == 0) {
        return;
    }
    GetSysTextStyle_313570();
    rg2d_prims(o, RG2D_SPRITE);
    rg2d_rgbaq_v(o, (const float *)(a8));
    rg2d_xyf(o, (f32)(a1 + a3 * 9 - a7 + 1),
                 (f32)(a2 + a4 * 15 - a7 + 3), 1.0f);
    rg2d_xyf(o, (f32)(a7 + (a1 + (a3 + a5) * 9) + 1),
                 (f32)(a7 + (a2 + (a4 + a6) * 15)), 1.0f);
    rg2d_flush(o);
}
