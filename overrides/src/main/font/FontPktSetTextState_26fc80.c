/* rg-override: replaces game/src/main/font/FontPktSetTextState_26fc80.c sha256 4e8458d281e40031015a82094b0e4b409a138db8176757edc1cd66bcd963b78a
 * why: emufinal lane api2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_FontPktSetTextState_26fc80 1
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

void FontPktSetTextState_26fc80(s32 p0)
{
    if (p0 != 0) {
        rg2d_blend_on(p0, 1);
        rg2d_blend_mode(p0, 1);
        rg2d_atest_on(p0, 1);
        rg2d_atest(p0, 6, 1);
        rg2d_ztest_on(RG2D_H(p0), 0);
        rg2d_zwrite_mask(p0, 0);
        rg2d_gouraud(p0, 1);
        rg2d_textured(p0, 1);
        rg2d_filter(p0, 0);
        rg2d_antialias(p0, 1);
    }
}
