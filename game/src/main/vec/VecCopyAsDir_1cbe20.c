/* rgp:protos */
#define RGP_SELF_VecCopyAsDir_1cbe20 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
typedef rg_u128 u128;

#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_vz1cbe20_t; /* rg:vu0bind vf0 */
/* #define vz1cbe20 RG_VU0_BIND_VF(0, rgvb_vz1cbe20_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v4_1cbe20_t; /* rg:vu0bind vf4 */
/* #define v4_1cbe20 RG_VU0_BIND_VF(4, rgvb_v4_1cbe20_t)  (rg:vu0plain: a local of each function) */


/* Copy a vector with w forced to 0.0f (vf0.w - vf0.w). */
void VecCopyAsDir_1cbe20(u128 *dst, u128 *src)
{  rg_u128 v4_1cbe20 = 0;
    v4_1cbe20 = *src;
    v4_1cbe20 = rgv_sub(v4_1cbe20, RGV_W, RGV_VF0, RGV_VF0);
    *dst = v4_1cbe20;
}
