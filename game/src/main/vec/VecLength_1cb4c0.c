/* rgp:protos */
#define RGP_SELF_VecLength_1cb4c0 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */

typedef rg_u128 u128;

#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_vf4_1cb4c0_t; /* rg:vu0bind vf4 */
/* #define vf4_1cb4c0 RG_VU0_BIND_VF(4, rgvb_vf4_1cb4c0_t)  (rg:vu0plain: a local of each function) */


/* |v.xyz| */
f32 VecLength_1cb4c0(void *v)
{  rg_u128 vf4_1cb4c0 = 0; float vq = 0.0f; rg_u128 g_a1 = 0;
    f32 r;
    vf4_1cb4c0 = *(u128 *)v;
    vf4_1cb4c0 = rgv_mul(vf4_1cb4c0, RGV_XYZ, vf4_1cb4c0, vf4_1cb4c0);
    vf4_1cb4c0 = rgv_addbc(vf4_1cb4c0, RGV_X, vf4_1cb4c0, vf4_1cb4c0, RGV_FY);
    vf4_1cb4c0 = rgv_addbc(vf4_1cb4c0, RGV_X, vf4_1cb4c0, vf4_1cb4c0, RGV_FZ);
    do { vq = rgv_sqrt(vf4_1cb4c0, RGV_FX); g_a1 = rgv_w32(g_a1, rgm_f2u(vq)); (r) = rgv_f(g_a1, 0); } while (0);
    return r;
}
