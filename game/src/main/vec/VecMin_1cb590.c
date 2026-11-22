/* rgp:protos */
#define RGP_SELF_VecMin_1cb590 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
typedef rg_u128 u128;

#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_v12_1cb590_t; /* rg:vu0bind vf12 */
/* #define v12_1cb590 RG_VU0_BIND_VF(12, rgvb_v12_1cb590_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v13_1cb590_t; /* rg:vu0bind vf13 */
/* #define v13_1cb590 RG_VU0_BIND_VF(13, rgvb_v13_1cb590_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v18_1cb590_t; /* rg:vu0bind vf18 */
/* #define v18_1cb590 RG_VU0_BIND_VF(18, rgvb_v18_1cb590_t)  (rg:vu0plain: a local of each function) */


void VecMin_1cb590(u128 *d, u128 *a, u128 *b)
{  rg_u128 v12_1cb590 = 0; rg_u128 v13_1cb590 = 0; rg_u128 v18_1cb590 = 0;
    v12_1cb590 = *a;
    v13_1cb590 = *b;
    v18_1cb590 = rgv_min(v18_1cb590, RGV_XYZW, v12_1cb590, v13_1cb590);
    *d = v18_1cb590;
}
