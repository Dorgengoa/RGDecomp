/* rg-override: replaces game/src/main/gfx/GsPktDrawLine3D_1cca80.c sha256 f5b92bdff5eb741cb6ba835aaee39713487b486dca8693515d90dee27b3f4f5f
 * why: emufinal lane api2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_GsPktDrawLine3D_1cca80 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

/*rgp*/
/*rgp*/
/*rgp*/
typedef rg_u128 u128;

/* Decoded by the pass-11 symbolic executor (build/w1_gen11.py):
   stores in listing order, return value read off $v0 at the jr,
   field types by ACCESS WIDTH.  The BUILD arbitrates -- this unit
   is here because its bytes are retail's bytes. */

s32 GsPktDrawLine3D_1cca80(s32 p0, s32 p1, s32 p2, s32 p3)
{
    u128 v50;
    u128 v40;
    s32 r0;
    s32 r1;
    s32 rv5;
    s32 r2;
    s32 r3;
    s32 r4;

    r0 = ProjectToScreen_15d340(&v40, p1);
    r1 = ProjectToScreen_15d340(&v50, p2);
    rv5 = r1;
    if ((r0 & r1) != 0) {
        r2 = (rg2d_rgbaq_v(p0, (const float *)(p3)), (s32)0);
        r3 = (rg2d_xy_vi(p0, (const int32_t *)(&v40)), (s32)0);
        r4 = (rg2d_xy_vi(p0, (const int32_t *)(&v50)), (s32)0);
        rv5 = r4;
    }
    return rv5;
}
