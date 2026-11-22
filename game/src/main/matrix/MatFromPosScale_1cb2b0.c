/* rgp:protos */
#define RGP_SELF_MatFromPosScale_1cb2b0 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */

typedef rg_u128 u128;

#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_vz_1cb2b0_t; /* rg:vu0bind vf0 */
/* #define vz_1cb2b0 RG_VU0_BIND_VF(0, rgvb_vz_1cb2b0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v4_1cb2b0_t; /* rg:vu0bind vf4 */
/* #define v4_1cb2b0 RG_VU0_BIND_VF(4, rgvb_v4_1cb2b0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v5_1cb2b0_t; /* rg:vu0bind vf5 */
/* #define v5_1cb2b0 RG_VU0_BIND_VF(5, rgvb_v5_1cb2b0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v6_1cb2b0_t; /* rg:vu0bind vf6 */
/* #define v6_1cb2b0 RG_VU0_BIND_VF(6, rgvb_v6_1cb2b0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v7_1cb2b0_t; /* rg:vu0bind vf7 */
/* #define v7_1cb2b0 RG_VU0_BIND_VF(7, rgvb_v7_1cb2b0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v9_1cb2b0_t; /* rg:vu0bind vf9 */
/* #define v9_1cb2b0 RG_VU0_BIND_VF(9, rgvb_v9_1cb2b0_t)  (rg:vu0plain: a local of each function) */


/* d = scale(s) with translation row src.xyz, w = 1 */
void MatFromPosScale_1cb2b0(u128 *d, u128 *src, f32 s)
{  rg_u128 v4_1cb2b0 = 0; rg_u128 v5_1cb2b0 = 0; rg_u128 v6_1cb2b0 = 0; rg_u128 v7_1cb2b0 = 0; rg_u128 v9_1cb2b0 = 0; rg_u128 g_a1 = 0;
    do { g_a1 = rgv_wf(g_a1, (s)); v9_1cb2b0 = g_a1; } while (0);
    v7_1cb2b0 = *src;
    if (d) {
        d = (u128 *)(s32)(u32)d;
    }
    v4_1cb2b0 = rgv_sub(v4_1cb2b0, RGV_XYZW, RGV_VF0, RGV_VF0);
    v5_1cb2b0 = rgv_sub(v5_1cb2b0, RGV_XYZW, RGV_VF0, RGV_VF0);
    v6_1cb2b0 = rgv_sub(v6_1cb2b0, RGV_XYZW, RGV_VF0, RGV_VF0);
    v4_1cb2b0 = rgv_addbc(v4_1cb2b0, RGV_X, v4_1cb2b0, v9_1cb2b0, RGV_FX);
    v5_1cb2b0 = rgv_addbc(v5_1cb2b0, RGV_Y, v5_1cb2b0, v9_1cb2b0, RGV_FX);
    v6_1cb2b0 = rgv_addbc(v6_1cb2b0, RGV_Z, v6_1cb2b0, v9_1cb2b0, RGV_FX);
    v7_1cb2b0 = rgv_mul(v7_1cb2b0, RGV_W, RGV_VF0, RGV_VF0);
    if (d) {
        d = (u128 *)(s32)(u32)d;
    }
    d[0] = v4_1cb2b0;
    d[1] = v5_1cb2b0;
    d[2] = v6_1cb2b0;
    d[3] = v7_1cb2b0;
}
