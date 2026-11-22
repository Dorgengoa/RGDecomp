/* rg-override: replaces game/src/overlays/insect/insect/insect_InsectBattleCellPrimSetup_4f7400.c sha256 cac76d1147a3f3e85fc9bd09984e14b024c731f20c91f414f59ddff563357a7a
 * why: emufinal lane world2d: GsPkt builder calls rewritten on the native 2D API rg2d (contract C1) */
/* rgp:protos */
#define RGP_SELF_insect_InsectBattleCellPrimSetup_4f7400 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"
/* insect 0x004F7400 -- 292 bytes, 73 instructions.
 * Resets a widget then re-applies the bits of the mask; -1 means "leave
 * everything reset".  The first parameter is unused. */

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
/*rgp*/
/*rgp*/

void insect_InsectBattleCellPrimSetup_4f7400(void *a, void *p, s32 mask)
{
    if (p != 0) {
        rg2d_blend_on(p, 1);
        rg2d_blend_mode(p, 1);
        rg2d_atest_on(p, 1);
        rg2d_atest(p, 6, 0);
        rg2d_origin_mode(p, 1);
        rg2d_gouraud(p, 1);
        rg2d_ztest_on(RG2D_H(p), 1);
        rg2d_ztest(p, 2);
        rg2d_zwrite_mask(p, 0);
        rg2d_textured(p, 1);
        rg2d_use_uv(p, 1);
        if (mask != -1) {
            if (mask & 1) {
                rg2d_blend_on(p, 0);
            }
            if (mask & 2) {
                rg2d_blend_mode(p, 2);
            }
            if (mask & 4) {
                rg2d_filter(p, 0);
            }
            if (mask & 8) {
                rg2d_use_uv(p, 0);
            }
        }
    }
}
