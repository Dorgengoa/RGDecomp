/* rg-override: replaces game/src/main/sound/SoundCalcSegmentVolPan_1b7d30.c sha256 b82306296f7bf2a00990f930604d1f48ef28e2a52cd4001e64dfad25b676e833
 * why: (emufinal integration) lane kern's C2 request: sync / loop calls */
/* rgp:protos */
#define RGP_SELF_SoundCalcSegmentVolPan_1b7d30 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_loop.h" /* rg-override: C2 kernel boundary */

/*rgp*/
/*rgp*/
typedef rg_u128 u128;

/* Decoded by the pass-11 symbolic executor (build/w1_gen11.py):
   stores in listing order, return value read off $v0 at the jr,
   field types by ACCESS WIDTH.  The BUILD arbitrates -- this unit
   is here because its bytes are retail's bytes. */

extern s32 D_00481480;

void SoundCalcSegmentVolPan_1b7d30(s32 p0, s32 p1, s32 p2, s32 p3, f32 fa0, f32 fa1)
{
    u128 v70;
    s32 r0;

    r0 = rg_loop_mask();
    PointSegmentClosest_13dcc0(&D_00481480, p2, p3, &v70);
    SoundCalcDistVolPan_1b7de0(p0, p1, &v70, fa0, fa1);
    if (r0 != 0) {
        rg_loop_unmask();
    }
}
