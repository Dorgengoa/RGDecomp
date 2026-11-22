/* rg-override: replaces game/src/main/gfx/GsPktSetScissorRows_26ff00.c sha256 f3c30da84e31660de21a258613ce0a35f104a4c22fb575eae23bd1e5e539517c
 * why: emufinal lane api2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_GsPktSetScissorRows_26ff00 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"


/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

void GsPktSetScissorRows_26ff00(s32 arg0, s32 arg1, s32 arg2)
{
    s32 temp_18;

    if (arg0 != 0) {
        temp_18 = DrawEnvGetWidth_1451e0(GetDrawCtx_15de80());
        rg2d_prims(arg0, RG2D_SPRITE);
        rg2d_scissor(arg0, 0, arg1, temp_18 - 1, arg2);
        rg2d_flush(arg0);
    }
}
