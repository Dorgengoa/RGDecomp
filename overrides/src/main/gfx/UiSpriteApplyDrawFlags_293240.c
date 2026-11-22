/* rg-override: replaces game/src/main/gfx/UiSpriteApplyDrawFlags_293240.c sha256 51d815393a58f5a21a6c6b1a9fd9c60743d5a826a7ef2e5466cc1b340e1558fe
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_UiSpriteApplyDrawFlags_293240 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

/*rgp*/
/*rgp*/

/* Decoded by the pass-11 symbolic executor (build/w1_gen11.py):
   stores in listing order, return value read off $v0 at the jr,
   field types by ACCESS WIDTH.  The BUILD arbitrates -- this unit
   is here because its bytes are retail's bytes. */

struct Obj0;

struct Obj0 {
    u8 pad000[0x1C];
    u16 m1C;
};

void UiSpriteApplyDrawFlags_293240(s32 p0, struct Obj0 *p1)
{
    u16 t0;
    u16 t1;

    t0 = p1->m1C;
    if ((t0 & 1) != 0) {
        rg2d_blend_mode(p0, 2);
    }
    t1 = p1->m1C;
    if ((t1 & 2) != 0) {
        rg2d_filter(p0, 1);
    } else {
        rg2d_filter(p0, 0);
    }
}
