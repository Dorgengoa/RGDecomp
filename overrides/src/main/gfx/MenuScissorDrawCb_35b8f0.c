/* rg-override: replaces game/src/main/gfx/MenuScissorDrawCb_35b8f0.c sha256 4e9a31ba7b765964b79c20cfde92f700ccd8441a0d989cb4960733dac63b0107
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_MenuScissorDrawCb_35b8f0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef struct P {
    u8 pad0[0x1E8];
    s32 x1E8;
    s32 x1EC;
    s32 x1F0;
    s32 x1F4;
} P;

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
extern P * D_00482388;

s32 MenuScissorDrawCb_35b8f0(s32 arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4)
{
    s32 x;
    s32 y;
    s32 x2;
    s32 y2;
    s32 t;
    s32 w;
    s32 h;
    P *p;

    if (arg4 != 0) {
        if (arg0 == 0) {
            return 1;
        }
        rg2d_prims(arg0, RG2D_SPRITE);
        x = D_00482388->x1E8 + 0x55;
        y = D_00482388->x1EC + 0x4F;
        x2 = x + (D_00482388->x1F0 + 1);
        y2 = y + (D_00482388->x1F4 + 1);
        rg2d_scissor(arg0, x, y, x2, y2);
        rg2d_flush(arg0);
        return 1;
    }
    if (arg0 == 0) {
        return 1;
    }
    t = GetDrawCtx_15de80();
    w = DrawEnvGetWidth_1451e0(t);
    h = DrawEnvGetHeight_1451d0(t);
    rg2d_prims(arg0, RG2D_SPRITE);
    rg2d_scissor(arg0, 0, 0, w - 1, h - 1);
    rg2d_flush(arg0);
    return 1;
}
