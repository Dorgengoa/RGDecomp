/* rg-override: replaces game/src/main/gs/GsPktSetup2DState_3892a0.c sha256 43924dc04f5cfb7648103764ecc9cd303a2743a6b000a273bf2dd28f4db3b2c3
 * why: emufinal lane api2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_GsPktSetup2DState_3892a0 1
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
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

/* Decoded by the pass-11 symbolic executor (build/w1_gen11.py):
   stores in listing order, return value read off $v0 at the jr,
   field types by ACCESS WIDTH.  The BUILD arbitrates -- this unit
   is here because its bytes are retail's bytes. */

void GsPktSetup2DState_3892a0(s32 p0)
{
    rg2d_blend_on(p0, 1);
    rg2d_antialias(p0, 0);
    rg2d_atest_on(p0, 1);
    rg2d_ztest_on(RG2D_H(p0), 0);
    rg2d_textured(p0, 1);
    rg2d_use_uv(p0, 1);
    rg2d_origin_mode(p0, 1);
    rg2d_filter(p0, 1);
    rg2d_zwrite_mask(p0, 1);
    rg2d_gouraud(p0, 0);
}
