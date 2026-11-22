/* rgp:protos */
#define RGP_SELF_TriNormal_1cb970 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */
typedef rg_u128 u128;
#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_v4_1cb970_t; /* rg:vu0bind vf4 */
/* #define v4_1cb970 RG_VU0_BIND_VF(4, rgvb_v4_1cb970_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v5_1cb970_t; /* rg:vu0bind vf5 */
/* #define v5_1cb970 RG_VU0_BIND_VF(5, rgvb_v5_1cb970_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v6_1cb970_t; /* rg:vu0bind vf6 */
/* #define v6_1cb970 RG_VU0_BIND_VF(6, rgvb_v6_1cb970_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v7_1cb970_t; /* rg:vu0bind vf7 */
/* #define v7_1cb970 RG_VU0_BIND_VF(7, rgvb_v7_1cb970_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_acc_1cb970_t; /* rg:vu0bind ACC */
/* #define acc_1cb970 RG_VU0_BIND_ACC(rgvb_acc_1cb970_t)  (rg:vu0plain: a local of each function) */


void TriNormal_1cb970(u128 *d, u128 *a, u128 *b, u128 *c)
{  rg_u128 v4_1cb970 = 0; rg_u128 v5_1cb970 = 0; rg_u128 v6_1cb970 = 0; rg_u128 v7_1cb970 = 0; rg_u128 acc_1cb970 = 0;
    v6_1cb970 = *c;
    v5_1cb970 = *b;
    v4_1cb970 = *a;
    if (d) {
        d = (u128 *)(s32)(u32)d;
    }
    v6_1cb970 = rgv_sub(v6_1cb970, RGV_XYZW, v6_1cb970, v5_1cb970);
    v5_1cb970 = rgv_sub(v5_1cb970, RGV_XYZW, v5_1cb970, v4_1cb970);
    acc_1cb970 = rgv_opmula(acc_1cb970, v5_1cb970, v6_1cb970);
    v7_1cb970 = rgv_opmsub(v7_1cb970, acc_1cb970, v6_1cb970, v5_1cb970);
    v7_1cb970 = rgv_sub(v7_1cb970, RGV_W, v7_1cb970, v7_1cb970);
    *d = v7_1cb970;
}
