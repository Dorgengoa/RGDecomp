/* rgp:protos */
#define RGP_SELF_BoxToCenterExtentsVu0Maybe_14ff40 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */

/* Pure VU0 macro-mode leaf: computes into vf7/vf10/vf11/vf12 and returns
   without storing them -- the caller picks the results up from the VU
   register file (file-scope register bindings here). mwcc intrinsics; only
   the ACC-destination ops are SDK macros (Vu0MulAccX, Vu0MulMatrixAccR in
   libvu0.h). D_0047DEE0 = {0.5f, 0, 0, 0} in .sdata (built with
   -sdatathreshold 16, config/toolchain.txt); the empty launder keeps its
   gp address in a register (`addiu v1,gp,..; lqc2 vf3,0(v1)`). */

#pragma vu0_mmi_reg_binding on

typedef rg_u128 u128_14ff40;

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_vz_14ff40_t; /* rg:vu0bind vf0 */
/* #define vz_14ff40 RG_VU0_BIND_VF(0, rgvb_vz_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v1_14ff40_t; /* rg:vu0bind vf1 */
/* #define v1_14ff40 RG_VU0_BIND_VF(1, rgvb_v1_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v2_14ff40_t; /* rg:vu0bind vf2 */
/* #define v2_14ff40 RG_VU0_BIND_VF(2, rgvb_v2_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v3_14ff40_t; /* rg:vu0bind vf3 */
/* #define v3_14ff40 RG_VU0_BIND_VF(3, rgvb_v3_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v5_14ff40_t; /* rg:vu0bind vf5 */
/* #define v5_14ff40 RG_VU0_BIND_VF(5, rgvb_v5_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v6_14ff40_t; /* rg:vu0bind vf6 */
/* #define v6_14ff40 RG_VU0_BIND_VF(6, rgvb_v6_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v7_14ff40_t; /* rg:vu0bind vf7 */
/* #define v7_14ff40 RG_VU0_BIND_VF(7, rgvb_v7_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v10_14ff40_t; /* rg:vu0bind vf10 */
/* #define v10_14ff40 RG_VU0_BIND_VF(10, rgvb_v10_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v11_14ff40_t; /* rg:vu0bind vf11 */
/* #define v11_14ff40 RG_VU0_BIND_VF(11, rgvb_v11_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v12_14ff40_t; /* rg:vu0bind vf12 */
/* #define v12_14ff40 RG_VU0_BIND_VF(12, rgvb_v12_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v13_14ff40_t; /* rg:vu0bind vf13 */
/* #define v13_14ff40 RG_VU0_BIND_VF(13, rgvb_v13_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_acc_14ff40_t; /* rg:vu0bind ACC */
/* #define acc_14ff40 RG_VU0_BIND_ACC(rgvb_acc_14ff40_t)  (rg:vu0plain: a local of each function) */


extern f32 D_0047DEE0[4];

void BoxToCenterExtentsVu0Maybe_14ff40(u128_14ff40 *a, u128_14ff40 *m)
{  rg_u128 v1_14ff40 = 0; rg_u128 v2_14ff40 = 0; rg_u128 v3_14ff40 = 0; rg_u128 v5_14ff40 = 0; rg_u128 v6_14ff40 = 0; rg_u128 v7_14ff40 = 0; rg_u128 v10_14ff40 = 0; rg_u128 v11_14ff40 = 0; rg_u128 v12_14ff40 = 0; rg_u128 v13_14ff40 = 0; rg_u128 acc_14ff40 = 0;
    u128_14ff40 *h = (u128_14ff40 *)D_0047DEE0;

    if (h) {
        h = (u128_14ff40 *)(s32)(u32)h;
    }
    v3_14ff40 = *h;
    v1_14ff40 = a[0];
    v2_14ff40 = a[1];
    acc_14ff40 = rgv_mulbc(acc_14ff40, RGV_XYZW, v1_14ff40, v3_14ff40, RGV_FX);
    v5_14ff40 = rgv_msubbc(v5_14ff40, RGV_XYZW, acc_14ff40, v2_14ff40, v3_14ff40, RGV_FX);
    v6_14ff40 = rgv_add(v6_14ff40, RGV_XYZW, v5_14ff40, v2_14ff40);
    v10_14ff40 = m[0];
    v11_14ff40 = m[1];
    v12_14ff40 = m[2];
    v13_14ff40 = m[3];
    do { acc_14ff40 = rgv_mulbc(acc_14ff40, RGV_XYZW, v10_14ff40, v6_14ff40, RGV_FX);           acc_14ff40 = rgv_maddbc(acc_14ff40, RGV_XYZW, acc_14ff40, v11_14ff40, v6_14ff40, RGV_FY);           acc_14ff40 = rgv_maddbc(acc_14ff40, RGV_XYZW, acc_14ff40, v12_14ff40, v6_14ff40, RGV_FZ); } while (0);
    v7_14ff40 = rgv_maddbc(v7_14ff40, RGV_XYZW, acc_14ff40, v13_14ff40, RGV_VF0, RGV_FW);
    v10_14ff40 = rgv_mulbc(v10_14ff40, RGV_XYZW, v10_14ff40, v5_14ff40, RGV_FX);
    v11_14ff40 = rgv_mulbc(v11_14ff40, RGV_XYZW, v11_14ff40, v5_14ff40, RGV_FY);
    v12_14ff40 = rgv_mulbc(v12_14ff40, RGV_XYZW, v12_14ff40, v5_14ff40, RGV_FZ);
}
