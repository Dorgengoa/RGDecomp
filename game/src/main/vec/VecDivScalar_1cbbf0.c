/* rgp:protos */
#define RGP_SELF_VecDivScalar_1cbbf0 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */

typedef rg_u128 u128;

#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_vz_1cbbf0_t; /* rg:vu0bind vf0 */
/* #define vz_1cbbf0 RG_VU0_BIND_VF(0, rgvb_vz_1cbbf0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v4_1cbbf0_t; /* rg:vu0bind vf4 */
/* #define v4_1cbbf0 RG_VU0_BIND_VF(4, rgvb_v4_1cbbf0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v5_1cbbf0_t; /* rg:vu0bind vf5 */
/* #define v5_1cbbf0 RG_VU0_BIND_VF(5, rgvb_v5_1cbbf0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v6_1cbbf0_t; /* rg:vu0bind vf6 */
/* #define v6_1cbbf0 RG_VU0_BIND_VF(6, rgvb_v6_1cbbf0_t)  (rg:vu0plain: a local of each function) */

typedef float __attribute__((aligned(4))) rgvb_q_1cbbf0_t; /* rg:vu0bind Q */
/* #define q_1cbbf0 RG_VU0_BIND_Q(rgvb_q_1cbbf0_t)  (rg:vu0plain: a local of each function) */


/* d = a / s */
void VecDivScalar_1cbbf0(u128 *d, u128 *a, f32 s)
{  rg_u128 v4_1cbbf0 = 0; rg_u128 v5_1cbbf0 = 0; rg_u128 v6_1cbbf0 = 0; float q_1cbbf0 = 0.0f; rg_u128 g_a1 = 0;
    do { g_a1 = rgv_wf(g_a1, (s)); v5_1cbbf0 = g_a1; } while (0);
    v4_1cbbf0 = *a;
    if (d) {
        d = (u128 *)(s32)(u32)d;
    }
    q_1cbbf0 = rgv_div(RGV_VF0, RGV_FW, v5_1cbbf0, RGV_FX);
    v6_1cbbf0 = rgv_muls(v6_1cbbf0, RGV_XYZW, v4_1cbbf0, q_1cbbf0);
    *d = v6_1cbbf0;
}

