/* rgp:protos */
#define RGP_SELF_MtxInverseAffine_1cb640 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */
typedef rg_u128 u128;
#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_vz_1cb640_t; /* rg:vu0bind vf0 */
/* #define vz_1cb640 RG_VU0_BIND_VF(0, rgvb_vz_1cb640_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v1_1cb640_t; /* rg:vu0bind vf1 */
/* #define v1_1cb640 RG_VU0_BIND_VF(1, rgvb_v1_1cb640_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v2_1cb640_t; /* rg:vu0bind vf2 */
/* #define v2_1cb640 RG_VU0_BIND_VF(2, rgvb_v2_1cb640_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v3_1cb640_t; /* rg:vu0bind vf3 */
/* #define v3_1cb640 RG_VU0_BIND_VF(3, rgvb_v3_1cb640_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v4_1cb640_t; /* rg:vu0bind vf4 */
/* #define v4_1cb640 RG_VU0_BIND_VF(4, rgvb_v4_1cb640_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v5_1cb640_t; /* rg:vu0bind vf5 */
/* #define v5_1cb640 RG_VU0_BIND_VF(5, rgvb_v5_1cb640_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v6_1cb640_t; /* rg:vu0bind vf6 */
/* #define v6_1cb640 RG_VU0_BIND_VF(6, rgvb_v6_1cb640_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v7_1cb640_t; /* rg:vu0bind vf7 */
/* #define v7_1cb640 RG_VU0_BIND_VF(7, rgvb_v7_1cb640_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v8_1cb640_t; /* rg:vu0bind vf8 */
/* #define v8_1cb640 RG_VU0_BIND_VF(8, rgvb_v8_1cb640_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v9_1cb640_t; /* rg:vu0bind vf9 */
/* #define v9_1cb640 RG_VU0_BIND_VF(9, rgvb_v9_1cb640_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_acc_1cb640_t; /* rg:vu0bind ACC */
/* #define acc_1cb640 RG_VU0_BIND_ACC(rgvb_acc_1cb640_t)  (rg:vu0plain: a local of each function) */

typedef float __attribute__((aligned(4))) rgvb_q_1cb640_t; /* rg:vu0bind Q */
/* #define q_1cb640 RG_VU0_BIND_Q(rgvb_q_1cb640_t)  (rg:vu0plain: a local of each function) */


f32 MtxInverseAffine_1cb640(u128 *d, u128 *m)
{  rg_u128 v1_1cb640 = 0; rg_u128 v2_1cb640 = 0; rg_u128 v3_1cb640 = 0; rg_u128 v4_1cb640 = 0; rg_u128 v5_1cb640 = 0; rg_u128 v6_1cb640 = 0; rg_u128 v7_1cb640 = 0; rg_u128 v8_1cb640 = 0; rg_u128 v9_1cb640 = 0; rg_u128 acc_1cb640 = 0; float q_1cb640 = 0.0f; rg_u128 g_a1 = 0; char *gp_a2 = 0; char *gp_a3 = 0; char *gp_t0 = 0;
    f32 det;

    do { const char *rg_m_ = (const char *)(m);           gp_a2 = (char *)(rg_m_ + 0x10); gp_a3 = (char *)(rg_m_ + 0x20);           gp_t0 = (char *)(rg_m_ + 0x30);           v1_1cb640 = rgv_ld(rg_m_); v2_1cb640 = rgv_ld(rg_m_ + 0x10);           v3_1cb640 = rgv_ld(rg_m_ + 0x20); v4_1cb640 = rgv_ld(rg_m_ + 0x30); } while (0);
    acc_1cb640 = rgv_opmula(acc_1cb640, v2_1cb640, v3_1cb640);
    v5_1cb640 = rgv_opmsub(v5_1cb640, acc_1cb640, v3_1cb640, v2_1cb640);
    v5_1cb640 = rgv_sub(v5_1cb640, RGV_W, RGV_VF0, RGV_VF0);
    v9_1cb640 = rgv_mul(v9_1cb640, RGV_XYZ, v5_1cb640, v1_1cb640);
    v9_1cb640 = rgv_addbc(v9_1cb640, RGV_X, v9_1cb640, v9_1cb640, RGV_FY);
    v9_1cb640 = rgv_addbc(v9_1cb640, RGV_X, v9_1cb640, v9_1cb640, RGV_FZ);
    do { q_1cb640 = rgv_div(RGV_VF0, RGV_FW, v9_1cb640, RGV_FX); g_a1 = v9_1cb640; (det) = rgv_f(g_a1, 0); } while (0);
    acc_1cb640 = rgv_opmula(acc_1cb640, v3_1cb640, v1_1cb640);
    v6_1cb640 = rgv_opmsub(v6_1cb640, acc_1cb640, v1_1cb640, v3_1cb640);
    v6_1cb640 = rgv_sub(v6_1cb640, RGV_W, RGV_VF0, RGV_VF0);
    acc_1cb640 = rgv_opmula(acc_1cb640, v1_1cb640, v2_1cb640);
    v7_1cb640 = rgv_opmsub(v7_1cb640, acc_1cb640, v2_1cb640, v1_1cb640);
    v7_1cb640 = rgv_sub(v7_1cb640, RGV_W, RGV_VF0, RGV_VF0);
    (q_1cb640);
    v5_1cb640 = rgv_muls(v5_1cb640, RGV_XYZ, v5_1cb640, q_1cb640);
    v6_1cb640 = rgv_muls(v6_1cb640, RGV_XYZ, v6_1cb640, q_1cb640);
    v7_1cb640 = rgv_muls(v7_1cb640, RGV_XYZ, v7_1cb640, q_1cb640);
    if (d) {
        d = (u128 *)(s32)(u32)d;
    }
    v9_1cb640 = rgv_addbc(v9_1cb640, RGV_Y, RGV_VF0, v6_1cb640, RGV_FX);
    v6_1cb640 = rgv_rot(v6_1cb640, RGV_X, v5_1cb640);
    v5_1cb640 = rgv_move(v5_1cb640, RGV_Y, v9_1cb640);
    v9_1cb640 = rgv_addbc(v9_1cb640, RGV_Z, RGV_VF0, v7_1cb640, RGV_FY);
    v7_1cb640 = rgv_rot(v7_1cb640, RGV_Y, v6_1cb640);
    v6_1cb640 = rgv_move(v6_1cb640, RGV_Z, v9_1cb640);
    v9_1cb640 = rgv_addbc(v9_1cb640, RGV_X, RGV_VF0, v5_1cb640, RGV_FZ);
    v5_1cb640 = rgv_addbc(v5_1cb640, RGV_Z, RGV_VF0, v7_1cb640, RGV_FX);
    v7_1cb640 = rgv_move(v7_1cb640, RGV_X, v9_1cb640);
    do { acc_1cb640 = rgv_mulbc(acc_1cb640, RGV_XYZ, v5_1cb640, v4_1cb640, RGV_FX);           acc_1cb640 = rgv_maddbc(acc_1cb640, RGV_XYZ, acc_1cb640, v6_1cb640, v4_1cb640, RGV_FY); } while (0);
    v8_1cb640 = rgv_maddbc(v8_1cb640, RGV_XYZ, acc_1cb640, v7_1cb640, v4_1cb640, RGV_FZ);
    v8_1cb640 = rgv_sub(v8_1cb640, RGV_XYZ, RGV_VF0, v8_1cb640);
    v8_1cb640 = rgv_mul(v8_1cb640, RGV_W, RGV_VF0, RGV_VF0);
    if (d) {
        d = (u128 *)(s32)(u32)d;
    }
    d[0] = v5_1cb640;
    d[1] = v6_1cb640;
    d[2] = v7_1cb640;
    d[3] = v8_1cb640;
    return det;
}
