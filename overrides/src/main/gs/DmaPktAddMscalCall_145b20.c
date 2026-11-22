/* rg-override: replaces game/src/main/gs/DmaPktAddMscalCall_145b20.c sha256 5a070f0baff7bd7e8957d777531aae7dbf252bdcfce60ab99509c2d72ab7272c
 * why: (emufinal finisher mesh r2) frame list through port/rg_fl.h (contract C3): the VU1 start this function
 * pushed is a record without effect (rg_fl_none: nothing runs VU code natively) and the CALL a nested list at the
 * list cursor (rg_fl_sub_next).  No compiled caller is left (the model / effect / shadow-caster emitters hand
 * typed draws); kept as the game's function.
 */
/* rgp:protos */
#define RGP_SELF_DmaPktAddMscalCall_145b20 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_fl.h"   /* [port] (emufinal) the frame list: contract C3 */

/*rgp*/
/*rgp*/

/* Decoded by the pass-11 symbolic executor (build/w1_gen11.py):
   stores in listing order, return value read off $v0 at the jr,
   field types by ACCESS WIDTH.  The BUILD arbitrates -- this unit
   is here because its bytes are retail's bytes. */


void DmaPktAddMscalCall_145b20(s32 p0, s32 p1)
{
    rg_fl_none((void *)*(u32 *)(p0 + 4));   /* the VU1 start's place (MSCAL 0x64): no effect */
    *(u32 *)(p0 + 4) += 16;
    rg_fl_sub_next((void *)p0, (u32)p1);
}
