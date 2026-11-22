/* rg-override: replaces game/src/main/gs/GsPktSetup2DState_26fdc0.c sha256 578ca4b40405b83fac39e5ab0c448f3b6d30513c27f1920ea1f2fdda99fa1af2
 * why: emufinal lane api2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_GsPktSetup2DState_26fdc0 1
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

void GsPktSetup2DState_26fdc0(s32 p0)
{
    if (p0 != 0) {
        rg2d_blend_on(p0, 1);
        rg2d_blend_mode(p0, 1);
        rg2d_atest_on(p0, 1);
        rg2d_atest(p0, 6, 1);
        rg2d_ztest_on(RG2D_H(p0), 0);
        rg2d_zwrite_mask(p0, 0);
        rg2d_gouraud(p0, 0);
        rg2d_textured(p0, 1);
        rg2d_filter(p0, 0);
        rg2d_antialias(p0, 1);
    }
}
