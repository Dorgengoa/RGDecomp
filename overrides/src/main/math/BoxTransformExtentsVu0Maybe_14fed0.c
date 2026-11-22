/* rg-override: replaces game/src/main/math/BoxTransformExtentsVu0Maybe_14fed0.c sha256 11a86623a10628d478fbb12fb83b8db395ae3aacbc4d29e9627c8889e67f96e1
 * why: cross-file VU0 register protocol (reads vf7/vf10-12 left by BoxToCenterExtentsVu0Maybe_14ff40); with RG_VU0_LOCAL the file
 * shares the named context `xfbox` (port/vu0_ctx.h, docs/NATIVE-CPU.md); otherwise verbatim */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "port/vmath_ctx.h" /* the xfbox protocol's shared values (was the named context xfbox) */
/* rgp:protos */
#define RGP_SELF_BoxTransformExtentsVu0Maybe_14fed0 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */

/* VU0 leaf: rotate the three axis vectors the caller left in vf10..vf12 by
 * the 3x3 part of m (lqc2 vf1..vf4), sum their absolute values (box extent)
 * into *e, and transform the point in vf7 by m into *d.
 * mwcc intrinsics on file-scope register bindings; only the ACC-destination
 * ops and the vf26 result are SDK macros (Vu0ApplyMatrix3Acc, Vu0AddAcc,
 * Vu0MulMatrixAcc, Vu0StoreAccW26 in libvu0.h). */

#pragma vu0_mmi_reg_binding on

typedef rg_u128 u128_14fed0;

typedef u128_14fed0 __attribute__((aligned(4))) rgvb_vz_14fed0_t; /* rg:vu0bind vf0 */
/* #define vz_14fed0 RG_VU0_BIND_VF(0, rgvb_vz_14fed0_t)  (rg:vu0plain: a local of each function) */

typedef u128_14fed0 __attribute__((aligned(4))) rgvb_v1_14fed0_t; /* rg:vu0bind vf1 */
/* #define v1_14fed0 RG_VU0_BIND_VF(1, rgvb_v1_14fed0_t)  (rg:vu0plain: a local of each function) */

typedef u128_14fed0 __attribute__((aligned(4))) rgvb_v2_14fed0_t; /* rg:vu0bind vf2 */
/* #define v2_14fed0 RG_VU0_BIND_VF(2, rgvb_v2_14fed0_t)  (rg:vu0plain: a local of each function) */

typedef u128_14fed0 __attribute__((aligned(4))) rgvb_v3_14fed0_t; /* rg:vu0bind vf3 */
/* #define v3_14fed0 RG_VU0_BIND_VF(3, rgvb_v3_14fed0_t)  (rg:vu0plain: a local of each function) */

typedef u128_14fed0 __attribute__((aligned(4))) rgvb_v4_14fed0_t; /* rg:vu0bind vf4 */
/* #define v4_14fed0 RG_VU0_BIND_VF(4, rgvb_v4_14fed0_t)  (rg:vu0plain: a local of each function) */

typedef u128_14fed0 __attribute__((aligned(4))) rgvb_v10_14fed0_t; /* rg:vu0bind vf10 */
/* #define v10_14fed0 RG_VU0_BIND_VF(10, rgvb_v10_14fed0_t)  (rg:vu0plain: a local of each function) */

typedef u128_14fed0 __attribute__((aligned(4))) rgvb_v11_14fed0_t; /* rg:vu0bind vf11 */
/* #define v11_14fed0 RG_VU0_BIND_VF(11, rgvb_v11_14fed0_t)  (rg:vu0plain: a local of each function) */

typedef u128_14fed0 __attribute__((aligned(4))) rgvb_v12_14fed0_t; /* rg:vu0bind vf12 */
/* #define v12_14fed0 RG_VU0_BIND_VF(12, rgvb_v12_14fed0_t)  (rg:vu0plain: a local of each function) */

typedef u128_14fed0 __attribute__((aligned(4))) rgvb_v20_14fed0_t; /* rg:vu0bind vf20 */
/* #define v20_14fed0 RG_VU0_BIND_VF(20, rgvb_v20_14fed0_t)  (rg:vu0plain: a local of each function) */

typedef u128_14fed0 __attribute__((aligned(4))) rgvb_v21_14fed0_t; /* rg:vu0bind vf21 */
/* #define v21_14fed0 RG_VU0_BIND_VF(21, rgvb_v21_14fed0_t)  (rg:vu0plain: a local of each function) */

typedef u128_14fed0 __attribute__((aligned(4))) rgvb_v22_14fed0_t; /* rg:vu0bind vf22 */
/* #define v22_14fed0 RG_VU0_BIND_VF(22, rgvb_v22_14fed0_t)  (rg:vu0plain: a local of each function) */

typedef u128_14fed0 __attribute__((aligned(4))) rgvb_v25_14fed0_t; /* rg:vu0bind vf25 */
/* #define v25_14fed0 RG_VU0_BIND_VF(25, rgvb_v25_14fed0_t)  (rg:vu0plain: a local of each function) */

typedef u128_14fed0 __attribute__((aligned(4))) rgvb_acc_14fed0_t; /* rg:vu0bind ACC */
/* #define acc_14fed0 RG_VU0_BIND_ACC(rgvb_acc_14fed0_t)  (rg:vu0plain: a local of each function) */


void BoxTransformExtentsVu0Maybe_14fed0(u128_14fed0 *e, u128_14fed0 *d, u128_14fed0 *m)
{
    rgv_ctx_xfbox.vf1 = m[0];
    rgv_ctx_xfbox.vf2 = m[1];
    rgv_ctx_xfbox.vf3 = m[2];
    rgv_ctx_xfbox.vf4 = m[3];
    do { rgv_ctx_xfbox.vacc = rgv_mulbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vf1, rgv_ctx_xfbox.vf10, RGV_FX);           rgv_ctx_xfbox.vacc = rgv_maddbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf2, rgv_ctx_xfbox.vf10, RGV_FY); } while (0);
    rgv_ctx_xfbox.vf20 = rgv_maddbc(rgv_ctx_xfbox.vf20, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf3, rgv_ctx_xfbox.vf10, RGV_FZ);
    do { rgv_ctx_xfbox.vacc = rgv_mulbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vf1, rgv_ctx_xfbox.vf11, RGV_FX);           rgv_ctx_xfbox.vacc = rgv_maddbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf2, rgv_ctx_xfbox.vf11, RGV_FY); } while (0);
    rgv_ctx_xfbox.vf21 = rgv_maddbc(rgv_ctx_xfbox.vf21, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf3, rgv_ctx_xfbox.vf11, RGV_FZ);
    do { rgv_ctx_xfbox.vacc = rgv_mulbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vf1, rgv_ctx_xfbox.vf12, RGV_FX);           rgv_ctx_xfbox.vacc = rgv_maddbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf2, rgv_ctx_xfbox.vf12, RGV_FY); } while (0);
    rgv_ctx_xfbox.vf22 = rgv_maddbc(rgv_ctx_xfbox.vf22, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf3, rgv_ctx_xfbox.vf12, RGV_FZ);
    rgv_ctx_xfbox.vf20 = rgv_abs(rgv_ctx_xfbox.vf20, RGV_XYZW, rgv_ctx_xfbox.vf20);
    rgv_ctx_xfbox.vf21 = rgv_abs(rgv_ctx_xfbox.vf21, RGV_XYZW, rgv_ctx_xfbox.vf21);
    rgv_ctx_xfbox.vf22 = rgv_abs(rgv_ctx_xfbox.vf22, RGV_XYZW, rgv_ctx_xfbox.vf22);
    rgv_ctx_xfbox.vacc = rgv_add(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vf20, rgv_ctx_xfbox.vf21);
    rgv_ctx_xfbox.vf25 = rgv_maddbc(rgv_ctx_xfbox.vf25, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf22, RGV_VF0, RGV_FW);
    do { rgv_ctx_xfbox.vacc = rgv_mulbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vf1, rgv_ctx_xfbox.vf7, RGV_FX);           rgv_ctx_xfbox.vacc = rgv_maddbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf2, rgv_ctx_xfbox.vf7, RGV_FY);           rgv_ctx_xfbox.vacc = rgv_maddbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf3, rgv_ctx_xfbox.vf7, RGV_FZ); } while (0);
    do { rgv_ctx_xfbox.vf26 = rgv_maddbc(rgv_ctx_xfbox.vf26, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf4, RGV_VF0, RGV_FW); rgv_st((void *)(d), rgv_ctx_xfbox.vf26); } while (0);
    *e = rgv_ctx_xfbox.vf25;
}
