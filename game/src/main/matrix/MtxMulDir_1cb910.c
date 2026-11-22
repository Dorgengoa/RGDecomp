/* rgp:protos */
#define RGP_SELF_MtxMulDir_1cb910 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */
typedef rg_u128 u128;
#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_v4_1cb910_t; /* rg:vu0bind vf4 */
/* #define v4_1cb910 RG_VU0_BIND_VF(4, rgvb_v4_1cb910_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v5_1cb910_t; /* rg:vu0bind vf5 */
/* #define v5_1cb910 RG_VU0_BIND_VF(5, rgvb_v5_1cb910_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v6_1cb910_t; /* rg:vu0bind vf6 */
/* #define v6_1cb910 RG_VU0_BIND_VF(6, rgvb_v6_1cb910_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v8_1cb910_t; /* rg:vu0bind vf8 */
/* #define v8_1cb910 RG_VU0_BIND_VF(8, rgvb_v8_1cb910_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v9_1cb910_t; /* rg:vu0bind vf9 */
/* #define v9_1cb910 RG_VU0_BIND_VF(9, rgvb_v9_1cb910_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_acc_1cb910_t; /* rg:vu0bind ACC */
/* #define acc_1cb910 RG_VU0_BIND_ACC(rgvb_acc_1cb910_t)  (rg:vu0plain: a local of each function) */


void MtxMulDir_1cb910(u128 *d, u128 *m, u128 *v)
{  rg_u128 v4_1cb910 = 0; rg_u128 v5_1cb910 = 0; rg_u128 v6_1cb910 = 0; rg_u128 v8_1cb910 = 0; rg_u128 v9_1cb910 = 0; rg_u128 acc_1cb910 = 0;
    v8_1cb910 = *v;
    v4_1cb910 = m[0];
    v5_1cb910 = m[1];
    v6_1cb910 = m[2];
    do { acc_1cb910 = rgv_mulbc(acc_1cb910, RGV_XYZW, v4_1cb910, v8_1cb910, RGV_FX);           acc_1cb910 = rgv_maddbc(acc_1cb910, RGV_XYZW, acc_1cb910, v5_1cb910, v8_1cb910, RGV_FY); } while (0);
    v9_1cb910 = rgv_maddbc(v9_1cb910, RGV_XYZW, acc_1cb910, v6_1cb910, v8_1cb910, RGV_FZ);
    *d = v9_1cb910;
}
