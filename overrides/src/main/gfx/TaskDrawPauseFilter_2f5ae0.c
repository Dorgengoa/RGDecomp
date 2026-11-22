/* rg-override: replaces game/src/main/gfx/TaskDrawPauseFilter_2f5ae0.c sha256 0de8e64d2e49608df53e3c224c54e7096453477c555eeb053229717c4c1ace8f
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_TaskDrawPauseFilter_2f5ae0 1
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
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

/* Decoded by the pass-11 symbolic executor (build/w1_gen11.py):
   stores in listing order, return value read off $v0 at the jr,
   field types by ACCESS WIDTH.  The BUILD arbitrates -- this unit
   is here because its bytes are retail's bytes. */

void TaskDrawPauseFilter_2f5ae0(void)
{
    s32 r0;
    s32 r1;

    r0 = GetDrawCtx_15de80();
    r1 = ((s32)DrawListBeginPrim_141b00(r0));
    rg2d_textured(r1, 0);
    rg2d_origin_mode(r1, 0);
    rg2d_blend_on(r1, 1);
    rg2d_blend_mode(r1, 1);
    rg2d_atest_on(r1, 1);
    rg2d_zwrite_mask(r1, 0);
    rg2d_ztest_on(RG2D_H(r1), 0);
    rg2d_filter(r1, 0);
    rg2d_prims(r1, RG2D_SPRITE);
    rg2d_rgbaq(r1, 0, 0, 0, 0x40);
    rg2d_xy(r1, 0, 0, 0);
    rg2d_xy(r1, 0x1FF, 0x1BF, 0);
    rg2d_flush(r1);
    DrawListEndPrim_141a20(r0);
}
