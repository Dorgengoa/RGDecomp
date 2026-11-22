/* rgp:protos */
#define RGP_SELF_VecAdd_1cbdc0 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
typedef rg_u128 u128;

#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_v4_1cbdc0_t; /* rg:vu0bind vf4 */
/* #define v4_1cbdc0 RG_VU0_BIND_VF(4, rgvb_v4_1cbdc0_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v5_1cbdc0_t; /* rg:vu0bind vf5 */
/* #define v5_1cbdc0 RG_VU0_BIND_VF(5, rgvb_v5_1cbdc0_t)  (rg:vu0plain: a local of each function) */


void VecAdd_1cbdc0(u128 *pd, u128 *pa, u128 *pb)
{  rg_u128 v4_1cbdc0 = 0; rg_u128 v5_1cbdc0 = 0;
    v5_1cbdc0 = *pb;
    v4_1cbdc0 = *pa;
    v4_1cbdc0 = rgv_add(v4_1cbdc0, RGV_XYZW, v4_1cbdc0, v5_1cbdc0);
    *pd = v4_1cbdc0;
}
