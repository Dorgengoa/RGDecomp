/* rgp:protos */
#define RGP_SELF_VecMinMax_1cb570 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
typedef rg_u128 u128;

#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_v12_1cb570_t; /* rg:vu0bind vf12 */
/* #define v12_1cb570 RG_VU0_BIND_VF(12, rgvb_v12_1cb570_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v13_1cb570_t; /* rg:vu0bind vf13 */
/* #define v13_1cb570 RG_VU0_BIND_VF(13, rgvb_v13_1cb570_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v17_1cb570_t; /* rg:vu0bind vf17 */
/* #define v17_1cb570 RG_VU0_BIND_VF(17, rgvb_v17_1cb570_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v18_1cb570_t; /* rg:vu0bind vf18 */
/* #define v18_1cb570 RG_VU0_BIND_VF(18, rgvb_v18_1cb570_t)  (rg:vu0plain: a local of each function) */


void VecMinMax_1cb570(u128 *mx, u128 *mn, u128 *a, u128 *b)
{  rg_u128 v12_1cb570 = 0; rg_u128 v13_1cb570 = 0; rg_u128 v17_1cb570 = 0; rg_u128 v18_1cb570 = 0;
    v12_1cb570 = *a;
    v13_1cb570 = *b;
    v17_1cb570 = rgv_max(v17_1cb570, RGV_XYZW, v12_1cb570, v13_1cb570);
    v18_1cb570 = rgv_min(v18_1cb570, RGV_XYZW, v12_1cb570, v13_1cb570);
    /* zero-word block split on a live pointer (scheduling barrier) */
    if (mx) {
        mx = (u128 *)(s32)(u32)mx;
    }
    *mx = v17_1cb570;
    *mn = v18_1cb570;
}
