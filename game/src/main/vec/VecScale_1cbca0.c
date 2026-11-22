/* rgp:protos */
#define RGP_SELF_VecScale_1cbca0 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */

typedef rg_u128 u128;

#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_v4_1cbca0_t; /* rg:vu0bind vf4 */
/* #define v4_1cbca0 RG_VU0_BIND_VF(4, rgvb_v4_1cbca0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v5_1cbca0_t; /* rg:vu0bind vf5 */
/* #define v5_1cbca0 RG_VU0_BIND_VF(5, rgvb_v5_1cbca0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v6_1cbca0_t; /* rg:vu0bind vf6 */
/* #define v6_1cbca0 RG_VU0_BIND_VF(6, rgvb_v6_1cbca0_t)  (rg:vu0plain: a local of each function) */


/* d = a * s (Sony-style sceVu0ScaleVector) */
void VecScale_1cbca0(u128 *d, u128 *a, f32 s)
{  rg_u128 v4_1cbca0 = 0; rg_u128 v5_1cbca0 = 0; rg_u128 v6_1cbca0 = 0; rg_u128 g_t0 = 0;
    do { g_t0 = rgv_wf(g_t0, (s)); v5_1cbca0 = g_t0; } while (0);
    v4_1cbca0 = *a;
    v6_1cbca0 = rgv_mulbc(v6_1cbca0, RGV_XYZW, v4_1cbca0, v5_1cbca0, RGV_FX);
    *d = v6_1cbca0;
}
