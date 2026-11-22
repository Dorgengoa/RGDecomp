/* rgp:protos */
#define RGP_SELF_CameraBaseGetPos_142e40 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
typedef rg_u128 u128;

#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_vz142e40_t; /* rg:vu0bind vf0 */
/* #define vz142e40 RG_VU0_BIND_VF(0, rgvb_vz142e40_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v1_142e40_t; /* rg:vu0bind vf1 */
/* #define v1_142e40 RG_VU0_BIND_VF(1, rgvb_v1_142e40_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v2_142e40_t; /* rg:vu0bind vf2 */
/* #define v2_142e40 RG_VU0_BIND_VF(2, rgvb_v2_142e40_t)  (rg:vu0plain: a local of each function) */


/* xyz of obj+0x40 -> *dst, keeping dst's w. */
void CameraBaseGetPos_142e40(u8 *obj, u128 *dst)
{  rg_u128 v1_142e40 = 0; rg_u128 v2_142e40 = 0;
    v1_142e40 = *(volatile u128 *)dst;
    v2_142e40 = *(volatile u128 *)(obj + 0x40);
    v1_142e40 = rgv_addbc(v1_142e40, RGV_XYZ, v2_142e40, RGV_VF0, RGV_FX);
    *dst = v1_142e40;
}
