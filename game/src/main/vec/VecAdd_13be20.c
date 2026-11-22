/* rgp:protos */
#define RGP_SELF_VecAdd_13be20 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "vec.h"

/* Vec4 add, VU0 macro mode. Four instructions and mwcc sinks the `sqc2` into
   the `jr`'s delay slot, which is what makes the five-word form come out
   exact. Written as assembly because COP2 is not expressible in C at all --
   the criterion the tree already set for earning a transcription. */

void VecAdd_13be20(Vec4 *pd, const Vec4 *pa, const Vec4 *pb)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0;
    { /* [port] vu0asm: asm block -> VU0 model */
vf4 = rgv_ld((char *)(pa)); /* lqc2      vf4, 0(pa) */
vf5 = rgv_ld((char *)(pb)); /* lqc2      vf5, 0(pb) */
vf6 = rgv_add(vf6, RGV_XYZW, vf4, vf5); /* vadd.xyzw vf6, vf4, vf5 */
rgv_st((char *)(pd), vf6); /* sqc2      vf6, 0(pd) */
}
}
