/* rgp:protos */
#define RGP_SELF_VecSub_13be40 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "vec.h"

/* Vec4 subtract, the sibling of VecAdd_13be20 -- same four instructions with
   `vsub` in place of `vadd`. CameraTrackUpdate_305960.cpp already names the pair
   `a + b` and `a - b`. */

void VecSub_13be40(Vec4 *pd, const Vec4 *pa, const Vec4 *pb)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0;
    { /* [port] vu0asm: asm block -> VU0 model */
vf4 = rgv_ld((char *)(pa)); /* lqc2      vf4, 0(pa) */
vf5 = rgv_ld((char *)(pb)); /* lqc2      vf5, 0(pb) */
vf6 = rgv_sub(vf6, RGV_XYZW, vf4, vf5); /* vsub.xyzw vf6, vf4, vf5 */
rgv_st((char *)(pd), vf6); /* sqc2      vf6, 0(pd) */
}
}
