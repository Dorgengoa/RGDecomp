/* rgp:protos */
#define RGP_SELF_VecDist_1cb420 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */

typedef rg_u128 u128;

#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_vf4_1cb420_t; /* rg:vu0bind vf4 */
/* #define vf4_1cb420 RG_VU0_BIND_VF(4, rgvb_vf4_1cb420_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_vf5_1cb420_t; /* rg:vu0bind vf5 */
/* #define vf5_1cb420 RG_VU0_BIND_VF(5, rgvb_vf5_1cb420_t)  (rg:vu0plain: a local of each function) */


/* xyz distance |a - b| */
f32 VecDist_1cb420(void *a, void *b)
{  rg_u128 vf4_1cb420 = 0; rg_u128 vf5_1cb420 = 0; float vq = 0.0f; rg_u128 g_a1 = 0;
    f32 r;
    vf4_1cb420 = *(u128 *)a;
    vf5_1cb420 = *(u128 *)b;
    vf4_1cb420 = rgv_sub(vf4_1cb420, RGV_XYZ, vf4_1cb420, vf5_1cb420);
    vf4_1cb420 = rgv_mul(vf4_1cb420, RGV_XYZ, vf4_1cb420, vf4_1cb420);
    vf4_1cb420 = rgv_addbc(vf4_1cb420, RGV_X, vf4_1cb420, vf4_1cb420, RGV_FY);
    vf4_1cb420 = rgv_addbc(vf4_1cb420, RGV_X, vf4_1cb420, vf4_1cb420, RGV_FZ);
    do { vq = rgv_sqrt(vf4_1cb420, RGV_FX); g_a1 = rgv_w32(g_a1, rgm_f2u(vq)); (r) = rgv_f(g_a1, 0); } while (0);
    return r;
}
