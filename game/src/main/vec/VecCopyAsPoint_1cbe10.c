/* rgp:protos */
#define RGP_SELF_VecCopyAsPoint_1cbe10 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
typedef rg_u128 u128;

#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_vz_1cbe10_t; /* rg:vu0bind vf0 */
/* #define vz_1cbe10 RG_VU0_BIND_VF(0, rgvb_vz_1cbe10_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v4_1cbe10_t; /* rg:vu0bind vf4 */
/* #define v4_1cbe10 RG_VU0_BIND_VF(4, rgvb_v4_1cbe10_t)  (rg:vu0plain: a local of each function) */


void VecCopyAsPoint_1cbe10(u128 *d, u128 *s)
{  rg_u128 v4_1cbe10 = 0;
    v4_1cbe10 = *s;
    v4_1cbe10 = rgv_mul(v4_1cbe10, RGV_W, RGV_VF0, RGV_VF0);
    *d = v4_1cbe10;
}
