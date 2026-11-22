/* rg-override: replaces game/src/main/gfx/MenuFadeDraw_29fe50.c sha256 e78ba0524f22d2e512b231921ddcbe24a4f0bda9a4801e3eb4978a9b592ae47f
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_MenuFadeDraw_29fe50 1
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
/*rgp*/
/*rgp*/

/* Decoded by the pass-11 symbolic executor (build/w1_gen11.py):
   stores in listing order, return value read off $v0 at the jr,
   field types by ACCESS WIDTH.  The BUILD arbitrates -- this unit
   is here because its bytes are retail's bytes. */

struct Obj0;

struct Obj0 {
    u8 pad000[0x4C];
    f32 m4C;
    u8 m50;
    u8 m51;
    u8 m52;
};

f32 MenuFadeDraw_29fe50(struct Obj0 *p0)
{
    f32 t0;
    s32 r0;
    s32 r1;
    f32 t1;
    u8 t2;
    u8 t3;
    u8 t4;
    s32 r13;
    s32 r14;

    t0 = p0->m4C;
    if (t0 > 0.0f) {
        r0 = GetDrawCtx_15de80();
        r1 = ((s32)DrawListBeginPrim_141b00(r0));
        rg2d_blend_on(r1, 1);
        rg2d_blend_mode(r1, 1);
        rg2d_atest_on(r1, 1);
        rg2d_atest(r1, 1, 0);
        rg2d_ztest_on(RG2D_H(r1), 0);
        rg2d_zwrite_mask(r1, 1);
        rg2d_filter(r1, 0);
        rg2d_textured(r1, 0);
        rg2d_prims(r1, RG2D_SPRITE);
        t1 = p0->m4C;
        t2 = p0->m50;
        t3 = p0->m51;
        t4 = p0->m52;
        rg2d_rgbaq(r1, t2, t3, t4, ((s32)(128.0f * t1)));
        rg2d_xy(r1, 0, 0, 0);
        r13 = DrawEnvGetWidth_1451e0(r0);
        r14 = DrawEnvGetHeight_1451d0(r0);
        rg2d_xy(r1, r13, r14, 0);
        rg2d_flush(r1);
        DrawListEndPrim_141a20(r0);
        return;
    }
    return 0.0f;
}
