/* rgp:protos */
#define RGP_SELF_VecScaleToLength_1cb510 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */

typedef rg_u128 u128;

#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_v4_1cb510_t; /* rg:vu0bind vf4 */
/* #define v4_1cb510 RG_VU0_BIND_VF(4, rgvb_v4_1cb510_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v5_1cb510_t; /* rg:vu0bind vf5 */
/* #define v5_1cb510 RG_VU0_BIND_VF(5, rgvb_v5_1cb510_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v6_1cb510_t; /* rg:vu0bind vf6 */
/* #define v6_1cb510 RG_VU0_BIND_VF(6, rgvb_v6_1cb510_t)  (rg:vu0plain: a local of each function) */

typedef float __attribute__((aligned(4))) rgvb_q_1cb510_t; /* rg:vu0bind Q */
/* #define q_1cb510 RG_VU0_BIND_Q(rgvb_q_1cb510_t)  (rg:vu0plain: a local of each function) */


/* d = a * (s / |a|)   (scale vector to length s) */
void VecScaleToLength_1cb510(u128 *d, u128 *a, f32 s)
{  rg_u128 v4_1cb510 = 0; rg_u128 v5_1cb510 = 0; rg_u128 v6_1cb510 = 0; float q_1cb510 = 0.0f; rg_u128 g_a1 = 0;
    v4_1cb510 = *a;
    do { g_a1 = rgv_wf(g_a1, (s)); v5_1cb510 = g_a1; } while (0);
    v6_1cb510 = rgv_mul(v6_1cb510, RGV_XYZW, v4_1cb510, v4_1cb510);
    v6_1cb510 = rgv_addbc(v6_1cb510, RGV_X, v6_1cb510, v6_1cb510, RGV_FY);
    v6_1cb510 = rgv_addbc(v6_1cb510, RGV_X, v6_1cb510, v6_1cb510, RGV_FZ);
    q_1cb510 = rgv_rsqrt(v5_1cb510, RGV_FX, v6_1cb510, RGV_FX);
    v4_1cb510 = rgv_muls(v4_1cb510, RGV_XYZW, v4_1cb510, q_1cb510);
    *d = v4_1cb510;
}
