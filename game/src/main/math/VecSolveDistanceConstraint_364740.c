/* rgp:protos */
#define RGP_SELF_VecSolveDistanceConstraint_364740 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "vec.h"
#include "port/vmath.h" /* was libvu0.h */

/* Separation-vector push-apart: two points p0/p1 are pushed apart along
   their difference vector until they are >= a apart (b is a secondary
   scale, e.g. an epsilon/response factor), using only the XY-plane
   (vf31 = (1,1,1,1); the vmaddz.x contribution from Z is discarded).
   VU0 macro code as mwcc intrinsics on file-scope register bindings; only
   the vf31 / ACC / bare-mfc1 pieces are the Vu0PushApart* SDK macros
   (include/libvu0.h). Same shape as VecNormalize_13bd90/QuatSlerp_13c270. */

#pragma vu0_mmi_reg_binding on

typedef rg_u128 u128_364740;

typedef u128_364740 __attribute__((aligned(4))) rgvb_v1_364740_t; /* rg:vu0bind vf1 */
/* #define v1_364740 RG_VU0_BIND_VF(1, rgvb_v1_364740_t)  (rg:vu0plain: a local of each function) */

typedef u128_364740 __attribute__((aligned(4))) rgvb_v2_364740_t; /* rg:vu0bind vf2 */
/* #define v2_364740 RG_VU0_BIND_VF(2, rgvb_v2_364740_t)  (rg:vu0plain: a local of each function) */

typedef u128_364740 __attribute__((aligned(4))) rgvb_v10_364740_t; /* rg:vu0bind vf10 */
/* #define v10_364740 RG_VU0_BIND_VF(10, rgvb_v10_364740_t)  (rg:vu0plain: a local of each function) */

typedef u128_364740 __attribute__((aligned(4))) rgvb_v11_364740_t; /* rg:vu0bind vf11 */
/* #define v11_364740 RG_VU0_BIND_VF(11, rgvb_v11_364740_t)  (rg:vu0plain: a local of each function) */

typedef u128_364740 __attribute__((aligned(4))) rgvb_v13_364740_t; /* rg:vu0bind vf13 */
/* #define v13_364740 RG_VU0_BIND_VF(13, rgvb_v13_364740_t)  (rg:vu0plain: a local of each function) */

typedef u128_364740 __attribute__((aligned(4))) rgvb_v14_364740_t; /* rg:vu0bind vf14 */
/* #define v14_364740 RG_VU0_BIND_VF(14, rgvb_v14_364740_t)  (rg:vu0plain: a local of each function) */

typedef u128_364740 __attribute__((aligned(4))) rgvb_v20_364740_t; /* rg:vu0bind vf20 */
/* #define v20_364740 RG_VU0_BIND_VF(20, rgvb_v20_364740_t)  (rg:vu0plain: a local of each function) */

typedef u128_364740 __attribute__((aligned(4))) rgvb_v21_364740_t; /* rg:vu0bind vf21 */
/* #define v21_364740 RG_VU0_BIND_VF(21, rgvb_v21_364740_t)  (rg:vu0plain: a local of each function) */

typedef u128_364740 __attribute__((aligned(4))) rgvb_v22_364740_t; /* rg:vu0bind vf22 */
/* #define v22_364740 RG_VU0_BIND_VF(22, rgvb_v22_364740_t)  (rg:vu0plain: a local of each function) */

typedef float __attribute__((aligned(4))) rgvb_q_364740_t; /* rg:vu0bind Q */
/* #define q_364740 RG_VU0_BIND_Q(rgvb_q_364740_t)  (rg:vu0plain: a local of each function) */


void VecSolveDistanceConstraint_364740(Vec4 *p0, Vec4 *p1, f32 a, f32 b)
{  rg_u128 v1_364740 = 0; rg_u128 v2_364740 = 0; rg_u128 vf6 = 0; rg_u128 v10_364740 = 0; rg_u128 v11_364740 = 0; rg_u128 vf12 = 0; rg_u128 v13_364740 = 0; rg_u128 v14_364740 = 0; rg_u128 v20_364740 = 0; rg_u128 v21_364740 = 0; rg_u128 v22_364740 = 0; rg_u128 vf31 = 0; rg_u128 vacc = 0; float q_364740 = 0.0f; rg_u128 g_a3 = 0; rg_u128 g_t0 = 0;
    v10_364740 = *(u128_364740 *)p0;
    v11_364740 = *(u128_364740 *)p1;
    do { vf31 = rgv_sub(vf31, RGV_XYZW, vf31, vf31);           vf31 = rgv_addbc(vf31, RGV_XYZW, vf31, RGV_VF0, RGV_FW); } while (0);
    v1_364740 = rgv_sub(v1_364740, RGV_XYZW, v10_364740, v11_364740);
    v2_364740 = rgv_mul(v2_364740, RGV_XYZ, v1_364740, v1_364740);
    do { g_a3 = rgv_wf(g_a3, (a)); g_t0 = rgv_wf(g_t0, (b));           vf12 = g_a3; v13_364740 = g_t0;           vacc = rgv_addbc(vacc, RGV_X, v2_364740, v2_364740, RGV_FY);           vf6 = rgv_maddbc(vf6, RGV_X, vacc, vf31, v2_364740, RGV_FZ); } while (0);
    do { q_364740 = rgv_rsqrt(vf12, RGV_FX, vf6, RGV_FX);           v14_364740 = rgv_sub(v14_364740, RGV_X, vf31, v13_364740); } while (0);
    q_364740 = (q_364740);
    v20_364740 = rgv_subs(v20_364740, RGV_X, vf31, q_364740);
    v13_364740 = rgv_mul(v13_364740, RGV_X, v13_364740, v20_364740);
    v14_364740 = rgv_mul(v14_364740, RGV_X, v14_364740, v20_364740);
    v21_364740 = rgv_mulbc(v21_364740, RGV_XYZW, v1_364740, v13_364740, RGV_FX);
    v22_364740 = rgv_mulbc(v22_364740, RGV_XYZW, v1_364740, v14_364740, RGV_FX);
    v10_364740 = rgv_sub(v10_364740, RGV_XYZW, v10_364740, v21_364740);
    v11_364740 = rgv_add(v11_364740, RGV_XYZW, v11_364740, v22_364740);
    if (p0) {
        p0 = (Vec4 *)(s32)(u32)p0;
    }
    *(u128_364740 *)p0 = v10_364740;
    *(u128_364740 *)p1 = v11_364740;
}
