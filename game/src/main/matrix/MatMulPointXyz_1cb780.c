/* rgp:protos */
#define RGP_SELF_MatMulPointXyz_1cb780 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */
typedef rg_u128 u128;
#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_v4_1cb780_t; /* rg:vu0bind vf4 */
/* #define v4_1cb780 RG_VU0_BIND_VF(4, rgvb_v4_1cb780_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v5_1cb780_t; /* rg:vu0bind vf5 */
/* #define v5_1cb780 RG_VU0_BIND_VF(5, rgvb_v5_1cb780_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v6_1cb780_t; /* rg:vu0bind vf6 */
/* #define v6_1cb780 RG_VU0_BIND_VF(6, rgvb_v6_1cb780_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v7_1cb780_t; /* rg:vu0bind vf7 */
/* #define v7_1cb780 RG_VU0_BIND_VF(7, rgvb_v7_1cb780_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v8_1cb780_t; /* rg:vu0bind vf8 */
/* #define v8_1cb780 RG_VU0_BIND_VF(8, rgvb_v8_1cb780_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v9_1cb780_t; /* rg:vu0bind vf9 */
/* #define v9_1cb780 RG_VU0_BIND_VF(9, rgvb_v9_1cb780_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_vz_1cb780_t; /* rg:vu0bind vf0 */
/* #define vz_1cb780 RG_VU0_BIND_VF(0, rgvb_vz_1cb780_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_acc_1cb780_t; /* rg:vu0bind ACC */
/* #define acc_1cb780 RG_VU0_BIND_ACC(rgvb_acc_1cb780_t)  (rg:vu0plain: a local of each function) */


void MatMulPointXyz_1cb780(u128 *d, u128 *m, f32 x, f32 y, f32 z)
{  rg_u128 v4_1cb780 = 0; rg_u128 v5_1cb780 = 0; rg_u128 v6_1cb780 = 0; rg_u128 v7_1cb780 = 0; rg_u128 v8_1cb780 = 0; rg_u128 v9_1cb780 = 0; rg_u128 acc_1cb780 = 0;
    f32 v[4] __attribute__((aligned(16))) = {x, y, z, 1.0f};
    u128 *p;
    p = (u128 *)(s32)v;
    if (d) {
        d = (u128 *)(s32)(u32)d;
    }
    v8_1cb780 = *p;
    if (d) {
        d = (u128 *)(s32)(u32)d;
    }
    v4_1cb780 = m[0];
    v5_1cb780 = m[1];
    v6_1cb780 = m[2];
    v7_1cb780 = m[3];
    do { acc_1cb780 = rgv_mulbc(acc_1cb780, RGV_XYZW, v4_1cb780, v8_1cb780, RGV_FX);           acc_1cb780 = rgv_maddbc(acc_1cb780, RGV_XYZW, acc_1cb780, v5_1cb780, v8_1cb780, RGV_FY);           acc_1cb780 = rgv_maddbc(acc_1cb780, RGV_XYZW, acc_1cb780, v6_1cb780, v8_1cb780, RGV_FZ); } while (0);
    v9_1cb780 = rgv_maddbc(v9_1cb780, RGV_XYZW, acc_1cb780, v7_1cb780, RGV_VF0, RGV_FW);
    *d = v9_1cb780;
}
