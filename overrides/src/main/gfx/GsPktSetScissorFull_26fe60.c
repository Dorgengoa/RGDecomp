/* rg-override: replaces game/src/main/gfx/GsPktSetScissorFull_26fe60.c sha256 0b76a282d1b4b0be5e02abc1b7520dcd7ce26a04b5e8cd729288b3384180af8f
 * why: emufinal lane api2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_GsPktSetScissorFull_26fe60 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

void GsPktSetScissorFull_26fe60(s32 arg0) {
    s32 temp_17;
    s32 temp_18;
    s32 temp_2;

    if (arg0 != 0) {
        temp_2 = GetDrawCtx_15de80();
        temp_18 = DrawEnvGetWidth_1451e0(temp_2);
        temp_17 = DrawEnvGetHeight_1451d0(temp_2);
        rg2d_prims(arg0, RG2D_SPRITE);
        rg2d_scissor(arg0, 0, 0, temp_18 - 1, temp_17 - 1);
        rg2d_flush(arg0);
    }
}
