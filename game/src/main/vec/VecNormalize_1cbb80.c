/* rgp:protos */
#define RGP_SELF_VecNormalize_1cbb80 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
typedef rg_u128 u128;

#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_vz_1cbb80_t; /* rg:vu0bind vf0 */
/* #define vz_1cbb80 RG_VU0_BIND_VF(0, rgvb_vz_1cbb80_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v4_1cbb80_t; /* rg:vu0bind vf4 */
/* #define v4_1cbb80 RG_VU0_BIND_VF(4, rgvb_v4_1cbb80_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v5_1cbb80_t; /* rg:vu0bind vf5 */
/* #define v5_1cbb80 RG_VU0_BIND_VF(5, rgvb_v5_1cbb80_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v6_1cbb80_t; /* rg:vu0bind vf6 */
/* #define v6_1cbb80 RG_VU0_BIND_VF(6, rgvb_v6_1cbb80_t)  (rg:vu0plain: a local of each function) */

typedef float __attribute__((aligned(4))) rgvb_q_1cbb80_t; /* rg:vu0bind Q */
/* #define q_1cbb80 RG_VU0_BIND_Q(rgvb_q_1cbb80_t)  (rg:vu0plain: a local of each function) */


void VecNormalize_1cbb80(u128 *d, u128 *a)
{  rg_u128 v4_1cbb80 = 0; rg_u128 v5_1cbb80 = 0; rg_u128 v6_1cbb80 = 0; float q_1cbb80 = 0.0f;
    v4_1cbb80 = *a;
    v5_1cbb80 = rgv_mul(v5_1cbb80, RGV_XYZ, v4_1cbb80, v4_1cbb80);
    v5_1cbb80 = rgv_addbc(v5_1cbb80, RGV_X, v5_1cbb80, v5_1cbb80, RGV_FY);
    v5_1cbb80 = rgv_addbc(v5_1cbb80, RGV_X, v5_1cbb80, v5_1cbb80, RGV_FZ);
    q_1cbb80 = rgv_sqrt(v5_1cbb80, RGV_FX);
    v5_1cbb80 = rgv_adds(v5_1cbb80, RGV_X, RGV_VF0, q_1cbb80);
    v6_1cbb80 = rgv_sub(v6_1cbb80, RGV_W, RGV_VF0, RGV_VF0);
    q_1cbb80 = rgv_div(RGV_VF0, RGV_FW, v5_1cbb80, RGV_FX);
    v6_1cbb80 = rgv_muls(v6_1cbb80, RGV_XYZ, v4_1cbb80, q_1cbb80);
    *d = v6_1cbb80;
}
