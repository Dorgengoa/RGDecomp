/* rgp:protos */
#define RGP_SELF_VecLength_13d4a0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "vec.h"

/* Length of a Vec4's xyz. The three squares are summed with two `vmr32`
   rotations rather than the `vaddy/vaddz` chain the quaternion dot product
   uses, and the square root comes back through VU0's Q register -- `vsqrt`,
   `vwaitq`, then `cfc2` out of $vi22 and `mtc1` into the float return.
   There is no path from Q to an FPR that does not go through a GPR. */

f32 VecLength_13d4a0(const Vec4 *pv)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf7 = 0; float vq = 0.0f; rg_u128 g_v0 = 0;
    f32 r;

    { /* [port] vu0asm: asm block -> VU0 model */
vf4 = rgv_ld((char *)(pv)); /* lqc2     vf4, 0(pv) */
vf4 = rgv_mul(vf4, RGV_XYZ, vf4, vf4); /* vmul.xyz vf4, vf4, vf4 */
vf5 = rgv_rot(vf5, RGV_XY, vf4); /* vmr32.xy vf5, vf4 */
vf6 = rgv_rot(vf6, RGV_X, vf5); /* vmr32.x  vf6, vf5 */
vf7 = rgv_add(vf7, RGV_X, vf4, vf5); /* vadd.x   vf7, vf4, vf5 */
vf5 = rgv_add(vf5, RGV_X, vf6, vf7); /* vadd.x   vf5, vf6, vf7 */
vq = rgv_sqrt(vf5, RGV_FX); /* vsqrt    Q, vf5x */
/* vwaitq */
g_v0 = rgv_w32(g_v0, rgm_f2u(vq)); /* cfc2.ni  $2, $vi22 */
(r) = rgv_f(g_v0, 0); /* mtc1     $2, r */
}
    return r;
}
