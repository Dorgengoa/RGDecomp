/* rgp:protos */
#define RGP_SELF_VecSinCos_1cbfb0 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */
typedef rg_u128 u128;
#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_vz_1cbfb0_t; /* rg:vu0bind vf0 */
/* #define vz_1cbfb0 RG_VU0_BIND_VF(0, rgvb_vz_1cbfb0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v4_1cbfb0_t; /* rg:vu0bind vf4 */
/* #define v4_1cbfb0 RG_VU0_BIND_VF(4, rgvb_v4_1cbfb0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v5_1cbfb0_t; /* rg:vu0bind vf5 */
/* #define v5_1cbfb0 RG_VU0_BIND_VF(5, rgvb_v5_1cbfb0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v6_1cbfb0_t; /* rg:vu0bind vf6 */
/* #define v6_1cbfb0 RG_VU0_BIND_VF(6, rgvb_v6_1cbfb0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v7_1cbfb0_t; /* rg:vu0bind vf7 */
/* #define v7_1cbfb0 RG_VU0_BIND_VF(7, rgvb_v7_1cbfb0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v8_1cbfb0_t; /* rg:vu0bind vf8 */
/* #define v8_1cbfb0 RG_VU0_BIND_VF(8, rgvb_v8_1cbfb0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v9_1cbfb0_t; /* rg:vu0bind vf9 */
/* #define v9_1cbfb0 RG_VU0_BIND_VF(9, rgvb_v9_1cbfb0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v10_1cbfb0_t; /* rg:vu0bind vf10 */
/* #define v10_1cbfb0 RG_VU0_BIND_VF(10, rgvb_v10_1cbfb0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v11_1cbfb0_t; /* rg:vu0bind vf11 */
/* #define v11_1cbfb0 RG_VU0_BIND_VF(11, rgvb_v11_1cbfb0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v12_1cbfb0_t; /* rg:vu0bind vf12 */
/* #define v12_1cbfb0 RG_VU0_BIND_VF(12, rgvb_v12_1cbfb0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v13_1cbfb0_t; /* rg:vu0bind vf13 */
/* #define v13_1cbfb0 RG_VU0_BIND_VF(13, rgvb_v13_1cbfb0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v14_1cbfb0_t; /* rg:vu0bind vf14 */
/* #define v14_1cbfb0 RG_VU0_BIND_VF(14, rgvb_v14_1cbfb0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_acc_1cbfb0_t; /* rg:vu0bind ACC */
/* #define acc_1cbfb0 RG_VU0_BIND_ACC(rgvb_acc_1cbfb0_t)  (rg:vu0plain: a local of each function) */

extern u128 D_0044B2C0[3];

void VecSinCos_1cbfb0(u128 *d, u128 *s)
{  rg_u128 v4_1cbfb0 = 0; rg_u128 v5_1cbfb0 = 0; rg_u128 v6_1cbfb0 = 0; rg_u128 v7_1cbfb0 = 0; rg_u128 v8_1cbfb0 = 0; rg_u128 v9_1cbfb0 = 0; rg_u128 v10_1cbfb0 = 0; rg_u128 v11_1cbfb0 = 0; rg_u128 v12_1cbfb0 = 0; rg_u128 v13_1cbfb0 = 0; rg_u128 v14_1cbfb0 = 0; rg_u128 acc_1cbfb0 = 0;
    u128 *k;

    k = (u128 *)(s32)D_0044B2C0;

    if (k) {
        k = (u128 *)(s32)(u32)k;
    }
    v4_1cbfb0 = *s;
    v5_1cbfb0 = k[0];
    v6_1cbfb0 = k[1];
    v7_1cbfb0 = k[2];
    if (d) {
        d = (u128 *)(s32)(u32)d;
    }
    v4_1cbfb0 = rgv_mulbc(v4_1cbfb0, RGV_W, RGV_VF0, v4_1cbfb0, RGV_FZ);
    v4_1cbfb0 = rgv_addbc(v4_1cbfb0, RGV_Y, RGV_VF0, v4_1cbfb0, RGV_FX);
    v4_1cbfb0 = rgv_subbc(v4_1cbfb0, RGV_XZ, v4_1cbfb0, v5_1cbfb0, RGV_FX);
    v4_1cbfb0 = rgv_abs(v4_1cbfb0, RGV_XYZW, v4_1cbfb0);
    v8_1cbfb0 = rgv_maxbc(v8_1cbfb0, RGV_XYZW, RGV_VF0, RGV_VF0, RGV_FW);
    do { acc_1cbfb0 = rgv_mulbc(acc_1cbfb0, RGV_XYZW, v4_1cbfb0, v5_1cbfb0, RGV_FY);           acc_1cbfb0 = rgv_msubbc(acc_1cbfb0, RGV_XYZW, acc_1cbfb0, v8_1cbfb0, v5_1cbfb0, RGV_FZ);           acc_1cbfb0 = rgv_maddbc(acc_1cbfb0, RGV_XYZW, acc_1cbfb0, v8_1cbfb0, v5_1cbfb0, RGV_FZ);           acc_1cbfb0 = rgv_msubbc(acc_1cbfb0, RGV_XYZW, acc_1cbfb0, v4_1cbfb0, v5_1cbfb0, RGV_FY); } while (0);
    v4_1cbfb0 = rgv_msubbc(v4_1cbfb0, RGV_XYZW, acc_1cbfb0, v8_1cbfb0, v6_1cbfb0, RGV_FX);
    v4_1cbfb0 = rgv_abs(v4_1cbfb0, RGV_XYZW, v4_1cbfb0);
    v4_1cbfb0 = rgv_subbc(v4_1cbfb0, RGV_XYZW, v4_1cbfb0, v6_1cbfb0, RGV_FY);
    v12_1cbfb0 = rgv_mul(v12_1cbfb0, RGV_XYZW, v4_1cbfb0, v4_1cbfb0);
    v11_1cbfb0 = rgv_mulbc(v11_1cbfb0, RGV_XYZW, v4_1cbfb0, v7_1cbfb0, RGV_FX);
    v9_1cbfb0 = rgv_mulbc(v9_1cbfb0, RGV_XYZW, v4_1cbfb0, v7_1cbfb0, RGV_FY);
    v10_1cbfb0 = rgv_mulbc(v10_1cbfb0, RGV_XYZW, v4_1cbfb0, v7_1cbfb0, RGV_FZ);
    v13_1cbfb0 = rgv_mul(v13_1cbfb0, RGV_XYZW, v12_1cbfb0, v12_1cbfb0);
    v11_1cbfb0 = rgv_mul(v11_1cbfb0, RGV_XYZW, v11_1cbfb0, v12_1cbfb0);
    acc_1cbfb0 = rgv_mul(acc_1cbfb0, RGV_XYZW, v9_1cbfb0, v12_1cbfb0);
    v9_1cbfb0 = rgv_mulbc(v9_1cbfb0, RGV_XYZW, v4_1cbfb0, v7_1cbfb0, RGV_FW);
    v14_1cbfb0 = rgv_mul(v14_1cbfb0, RGV_XYZW, v13_1cbfb0, v13_1cbfb0);
    do { acc_1cbfb0 = rgv_madd(acc_1cbfb0, RGV_XYZW, acc_1cbfb0, v11_1cbfb0, v13_1cbfb0);           acc_1cbfb0 = rgv_madd(acc_1cbfb0, RGV_XYZW, acc_1cbfb0, v10_1cbfb0, v13_1cbfb0);           acc_1cbfb0 = rgv_maddbc(acc_1cbfb0, RGV_XYZW, acc_1cbfb0, v4_1cbfb0, v5_1cbfb0, RGV_FW); } while (0);
    v4_1cbfb0 = rgv_madd(v4_1cbfb0, RGV_XYZW, acc_1cbfb0, v9_1cbfb0, v14_1cbfb0);
    *d = v4_1cbfb0;
}
