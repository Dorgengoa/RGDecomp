/* rg-override: replaces game/src/main/gfx/DrawColorRect_1cc040.c sha256 79c8c918eeceb9ed6cb5721bfb09c019484df96d0e826b1705faf7b67061b57c
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_DrawColorRect_1cc040 1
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

/* Decoded by the pass-11 symbolic executor (build/w1_gen11.py):
   stores in listing order, return value read off $v0 at the jr,
   field types by ACCESS WIDTH.  The BUILD arbitrates -- this unit
   is here because its bytes are retail's bytes. */

void DrawColorRect_1cc040(s32 p0, s32 p1, s32 p2, s32 p3, s32 p4)
{
    s32 r0;
    s32 r1;

    r0 = GetDrawCtx_15de80();
    r1 = ((s32)DrawListBeginPrim_141b00(r0));
    rg2d_origin_mode(r1, 0);
    rg2d_zwrite_mask(r1, 1);
    rg2d_textured(r1, 0);
    rg2d_blend_on(r1, 1);
    rg2d_blend_mode(r1, 1);
    rg2d_atest_on(r1, 1);
    rg2d_ztest_on(RG2D_H(r1), 0);
    rg2d_prims(r1, RG2D_SPRITE);
    rg2d_rgbaq_v(r1, (const float *)(p4));
    rg2d_xy(r1, p0, p1, 0);
    rg2d_xy(r1, (p0 + p2), (p1 + p3), 0);
    rg2d_flush(r1);
    DrawListEndPrim_141a20(r0);
}
