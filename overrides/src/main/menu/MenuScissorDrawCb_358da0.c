/* rg-override: replaces game/src/main/menu/MenuScissorDrawCb_358da0.c sha256 a2f3f321f7a0e7c66d6719222493aa8b71490eef9ac3caf7ba45d9960a83acb4
 * why: emufinal lane ui2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_MenuScissorDrawCb_358da0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef struct P {
    u8 pad0[0x138];
    s32 handle;
    u8 pad13c[0x154-0x13C];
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
/*rgp*/
extern P * D_00482380;

s32 MenuScissorDrawCb_358da0(s32 arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4)
{
    s32 x;
    s32 y;
    s32 x2;
    s32 y2;
    s32 t;
    s32 w;
    s32 h;
    P *p;
    u8 *item;

    if (arg4 != 0) {
        if (arg0 == 0) {
            return 1;
        }
        rg2d_prims(arg0, RG2D_SPRITE);
        item=UiEntryListGetCurrentData_28ec60(D_00482380->handle);
        x = D_00482380->x1E8 + 0x77;
        y = D_00482380->x1EC + 0x4E + *(s16 *)(item+0x12) * *(s16 *)(item+6);
        x2 = x + (D_00482380->x1F0 + 1);
        y2 = y + (D_00482380->x1F4 + 1);
        rg2d_scissor(RG2D_H(arg0), x, y, x2, y2);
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
    rg2d_scissor(RG2D_H(arg0), 0, 0, w - 1, h - 1);
    rg2d_flush(arg0);
    return 1;
}
