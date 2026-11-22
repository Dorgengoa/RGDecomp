/* rgp:protos */
#define RGP_SELF_VecNormalize_13bd90 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "vec.h"

/* Normalise xyz. The reciprocal length comes back through VU0's Q register
   twice -- once for the square root and once for the divide -- and the two
   vnops between them are the vaddq latency, not padding. The
   "vsub vf6, vf0, vf0" zeroes the destination's w while the divide is still
   in flight. */

void VecNormalize_13bd90(Vec4 *pd, const Vec4 *pv)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; float vq = 0.0f;
    { /* [port] vu0asm: asm block -> VU0 model */
vf4 = rgv_ld((char *)(pv)); /* lqc2       vf4, 0(pv) */
vf5 = rgv_mul(vf5, RGV_XYZ, vf4, vf4); /* vmul.xyz   vf5, vf4, vf4 */
vf5 = rgv_addbc(vf5, RGV_X, vf5, vf5, RGV_FY); /* vaddy.x    vf5, vf5, vf5y */
vf5 = rgv_addbc(vf5, RGV_X, vf5, vf5, RGV_FZ); /* vaddz.x    vf5, vf5, vf5z */
vq = rgv_sqrt(vf5, RGV_FX); /* vsqrt      Q, vf5x */
/* vwaitq */
vf5 = rgv_adds(vf5, RGV_X, RGV_VF0, vq); /* vaddq.x    vf5, vf0, Q */
/* vnop */
/* vnop */
vq = rgv_div(RGV_VF0, RGV_FW, vf5, RGV_FX); /* vdiv       Q, vf0w, vf5x */
vf6 = rgv_sub(vf6, RGV_XYZW, RGV_VF0, RGV_VF0); /* vsub.xyzw  vf6, vf0, vf0 */
/* vwaitq */
vf6 = rgv_muls(vf6, RGV_XYZ, vf4, vq); /* vmulq.xyz  vf6, vf4, Q */
rgv_st((char *)(pd), vf6); /* sqc2       vf6, 0(pd) */
}
}
