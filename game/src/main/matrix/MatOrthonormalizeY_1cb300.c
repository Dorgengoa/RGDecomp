/* rgp:protos */
#define RGP_SELF_MatOrthonormalizeY_1cb300 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */
typedef rg_u128 u128;
#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_vz_1cb300_t; /* rg:vu0bind vf0 */
/* #define vz_1cb300 RG_VU0_BIND_VF(0, rgvb_vz_1cb300_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v4_1cb300_t; /* rg:vu0bind vf4 */
/* #define v4_1cb300 RG_VU0_BIND_VF(4, rgvb_v4_1cb300_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v5_1cb300_t; /* rg:vu0bind vf5 */
/* #define v5_1cb300 RG_VU0_BIND_VF(5, rgvb_v5_1cb300_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v6_1cb300_t; /* rg:vu0bind vf6 */
/* #define v6_1cb300 RG_VU0_BIND_VF(6, rgvb_v6_1cb300_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v7_1cb300_t; /* rg:vu0bind vf7 */
/* #define v7_1cb300 RG_VU0_BIND_VF(7, rgvb_v7_1cb300_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v8_1cb300_t; /* rg:vu0bind vf8 */
/* #define v8_1cb300 RG_VU0_BIND_VF(8, rgvb_v8_1cb300_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_acc_1cb300_t; /* rg:vu0bind ACC */
/* #define acc_1cb300 RG_VU0_BIND_ACC(rgvb_acc_1cb300_t)  (rg:vu0plain: a local of each function) */

typedef float __attribute__((aligned(4))) rgvb_q_1cb300_t; /* rg:vu0bind Q */
/* #define q_1cb300 RG_VU0_BIND_Q(rgvb_q_1cb300_t)  (rg:vu0plain: a local of each function) */


void MatOrthonormalizeY_1cb300(u128 *d, u128 *m)
{  rg_u128 v4_1cb300 = 0; rg_u128 v5_1cb300 = 0; rg_u128 v6_1cb300 = 0; rg_u128 v7_1cb300 = 0; rg_u128 v8_1cb300 = 0; rg_u128 acc_1cb300 = 0; float q_1cb300 = 0.0f;
    v5_1cb300 = m[1];
    v6_1cb300 = m[2];
    v7_1cb300 = m[3];
    if (d) {
        d = (u128 *)(s32)(u32)d;
    }
    v8_1cb300 = rgv_mul(v8_1cb300, RGV_XYZ, v5_1cb300, v5_1cb300);
    v8_1cb300 = rgv_addbc(v8_1cb300, RGV_X, v8_1cb300, v8_1cb300, RGV_FY);
    v8_1cb300 = rgv_addbc(v8_1cb300, RGV_X, v8_1cb300, v8_1cb300, RGV_FZ);
    do { q_1cb300 = rgv_sqrt(v8_1cb300, RGV_FX); v4_1cb300 = rgv_sub(v4_1cb300, RGV_W, RGV_VF0, RGV_VF0); } while (0);
    v8_1cb300 = rgv_adds(v8_1cb300, RGV_X, RGV_VF0, q_1cb300);
    v5_1cb300 = rgv_sub(v5_1cb300, RGV_W, RGV_VF0, RGV_VF0);
    q_1cb300 = rgv_div(RGV_VF0, RGV_FW, v8_1cb300, RGV_FX);
    v5_1cb300 = rgv_muls(v5_1cb300, RGV_XYZ, v5_1cb300, q_1cb300);
    acc_1cb300 = rgv_opmula(acc_1cb300, v5_1cb300, v6_1cb300);
    v4_1cb300 = rgv_opmsub(v4_1cb300, acc_1cb300, v6_1cb300, v5_1cb300);
    v8_1cb300 = rgv_mul(v8_1cb300, RGV_XYZ, v4_1cb300, v4_1cb300);
    v8_1cb300 = rgv_addbc(v8_1cb300, RGV_X, v8_1cb300, v8_1cb300, RGV_FY);
    v8_1cb300 = rgv_addbc(v8_1cb300, RGV_X, v8_1cb300, v8_1cb300, RGV_FZ);
    do { q_1cb300 = rgv_sqrt(v8_1cb300, RGV_FX); v6_1cb300 = rgv_sub(v6_1cb300, RGV_W, RGV_VF0, RGV_VF0); } while (0);
    v8_1cb300 = rgv_adds(v8_1cb300, RGV_X, RGV_VF0, q_1cb300);
    v7_1cb300 = rgv_mul(v7_1cb300, RGV_W, RGV_VF0, RGV_VF0);
    q_1cb300 = rgv_div(RGV_VF0, RGV_FW, v8_1cb300, RGV_FX);
    v4_1cb300 = rgv_muls(v4_1cb300, RGV_XYZ, v4_1cb300, q_1cb300);
    acc_1cb300 = rgv_opmula(acc_1cb300, v4_1cb300, v5_1cb300);
    v6_1cb300 = rgv_opmsub(v6_1cb300, acc_1cb300, v5_1cb300, v4_1cb300);
    if (d) {
        d = (u128 *)(s32)(u32)d;
    }
    d[0] = v4_1cb300;
    d[1] = v5_1cb300;
    d[2] = v6_1cb300;
    d[3] = v7_1cb300;
}
