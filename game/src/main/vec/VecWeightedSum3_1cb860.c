/* rgp:protos */
#define RGP_SELF_VecWeightedSum3_1cb860 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */
typedef rg_u128 u128;
#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_v4_1cb860_t; /* rg:vu0bind vf4 */
/* #define v4_1cb860 RG_VU0_BIND_VF(4, rgvb_v4_1cb860_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v5_1cb860_t; /* rg:vu0bind vf5 */
/* #define v5_1cb860 RG_VU0_BIND_VF(5, rgvb_v5_1cb860_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v6_1cb860_t; /* rg:vu0bind vf6 */
/* #define v6_1cb860 RG_VU0_BIND_VF(6, rgvb_v6_1cb860_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v9_1cb860_t; /* rg:vu0bind vf9 */
/* #define v9_1cb860 RG_VU0_BIND_VF(9, rgvb_v9_1cb860_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v10_1cb860_t; /* rg:vu0bind vf10 */
/* #define v10_1cb860 RG_VU0_BIND_VF(10, rgvb_v10_1cb860_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_acc_1cb860_t; /* rg:vu0bind ACC */
/* #define acc_1cb860 RG_VU0_BIND_ACC(rgvb_acc_1cb860_t)  (rg:vu0plain: a local of each function) */


void VecWeightedSum3_1cb860(u128 *d, u128 *a, u128 *b, u128 *c, f32 wa, f32 wb, f32 wc)
{  rg_u128 v4_1cb860 = 0; rg_u128 v5_1cb860 = 0; rg_u128 v6_1cb860 = 0; rg_u128 vf8 = 0; rg_u128 v9_1cb860 = 0; rg_u128 v10_1cb860 = 0; rg_u128 acc_1cb860 = 0; rg_u128 g_a1 = 0; rg_u128 g_a2 = 0; rg_u128 g_a3 = 0;
    do { g_a1 = rgv_wf(g_a1, (wa)); g_a2 = rgv_wf(g_a2, (wb)); g_a3 = rgv_wf(g_a3, (wc)); } while (0);
    v4_1cb860 = *a;
    v5_1cb860 = *b;
    v6_1cb860 = *c;
    do { vf8 = g_a1; v9_1cb860 = g_a2; v10_1cb860 = g_a3;           acc_1cb860 = rgv_mulbc(acc_1cb860, RGV_XYZW, v4_1cb860, vf8, RGV_FX);           acc_1cb860 = rgv_maddbc(acc_1cb860, RGV_XYZW, acc_1cb860, v5_1cb860, v9_1cb860, RGV_FX); } while (0);
    v9_1cb860 = rgv_maddbc(v9_1cb860, RGV_XYZW, acc_1cb860, v6_1cb860, v10_1cb860, RGV_FX);
    *d = v9_1cb860;
}
