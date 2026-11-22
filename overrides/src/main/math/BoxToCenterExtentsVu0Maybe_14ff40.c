/* rg-override: replaces game/src/main/math/BoxToCenterExtentsVu0Maybe_14ff40.c sha256 aef4a847d5075028560d53fdd892d2cbdcde550709d29753da39cb2336ba80c9
 * why: cross-file VU0 register protocol (loads the box extents/center (vf7) and the matrix (vf10-12) that BoxTransformExtentsVu0Maybe_14fed0 reads); with RG_VU0_LOCAL the file
 * shares the named context `xfbox` (port/vu0_ctx.h, docs/NATIVE-CPU.md); otherwise verbatim */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "port/vmath_ctx.h" /* the xfbox protocol's shared values (was the named context xfbox) */
/* rgp:protos */
#define RGP_SELF_BoxToCenterExtentsVu0Maybe_14ff40 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */

/* Pure VU0 macro-mode leaf: computes into vf7/vf10/vf11/vf12 and returns
   without storing them -- the caller picks the results up from the VU
   register file (file-scope register bindings here). mwcc intrinsics; only
   the ACC-destination ops are SDK macros (Vu0MulAccX, Vu0MulMatrixAccR in
   libvu0.h). D_0047DEE0 = {0.5f, 0, 0, 0} in .sdata (built with
   -sdatathreshold 16, config/toolchain.txt); the empty launder keeps its
   gp address in a register (`addiu v1,gp,..; lqc2 vf3,0(v1)`). */

#pragma vu0_mmi_reg_binding on

typedef rg_u128 u128_14ff40;

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_vz_14ff40_t; /* rg:vu0bind vf0 */
/* #define vz_14ff40 RG_VU0_BIND_VF(0, rgvb_vz_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v1_14ff40_t; /* rg:vu0bind vf1 */
/* #define v1_14ff40 RG_VU0_BIND_VF(1, rgvb_v1_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v2_14ff40_t; /* rg:vu0bind vf2 */
/* #define v2_14ff40 RG_VU0_BIND_VF(2, rgvb_v2_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v3_14ff40_t; /* rg:vu0bind vf3 */
/* #define v3_14ff40 RG_VU0_BIND_VF(3, rgvb_v3_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v5_14ff40_t; /* rg:vu0bind vf5 */
/* #define v5_14ff40 RG_VU0_BIND_VF(5, rgvb_v5_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v6_14ff40_t; /* rg:vu0bind vf6 */
/* #define v6_14ff40 RG_VU0_BIND_VF(6, rgvb_v6_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v7_14ff40_t; /* rg:vu0bind vf7 */
/* #define v7_14ff40 RG_VU0_BIND_VF(7, rgvb_v7_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v10_14ff40_t; /* rg:vu0bind vf10 */
/* #define v10_14ff40 RG_VU0_BIND_VF(10, rgvb_v10_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v11_14ff40_t; /* rg:vu0bind vf11 */
/* #define v11_14ff40 RG_VU0_BIND_VF(11, rgvb_v11_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v12_14ff40_t; /* rg:vu0bind vf12 */
/* #define v12_14ff40 RG_VU0_BIND_VF(12, rgvb_v12_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_v13_14ff40_t; /* rg:vu0bind vf13 */
/* #define v13_14ff40 RG_VU0_BIND_VF(13, rgvb_v13_14ff40_t)  (rg:vu0plain: a local of each function) */

typedef u128_14ff40 __attribute__((aligned(4))) rgvb_acc_14ff40_t; /* rg:vu0bind ACC */
/* #define acc_14ff40 RG_VU0_BIND_ACC(rgvb_acc_14ff40_t)  (rg:vu0plain: a local of each function) */


extern f32 D_0047DEE0[4];

void BoxToCenterExtentsVu0Maybe_14ff40(u128_14ff40 *a, u128_14ff40 *m)
{
    u128_14ff40 *h = (u128_14ff40 *)D_0047DEE0;

    if (h) {
        h = (u128_14ff40 *)(s32)(u32)h;
    }
    rgv_ctx_xfbox.vf3 = *h;
    rgv_ctx_xfbox.vf1 = a[0];
    rgv_ctx_xfbox.vf2 = a[1];
    rgv_ctx_xfbox.vacc = rgv_mulbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vf1, rgv_ctx_xfbox.vf3, RGV_FX);
    rgv_ctx_xfbox.vf5 = rgv_msubbc(rgv_ctx_xfbox.vf5, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf2, rgv_ctx_xfbox.vf3, RGV_FX);
    rgv_ctx_xfbox.vf6 = rgv_add(rgv_ctx_xfbox.vf6, RGV_XYZW, rgv_ctx_xfbox.vf5, rgv_ctx_xfbox.vf2);
    rgv_ctx_xfbox.vf10 = m[0];
    rgv_ctx_xfbox.vf11 = m[1];
    rgv_ctx_xfbox.vf12 = m[2];
    rgv_ctx_xfbox.vf13 = m[3];
    do { rgv_ctx_xfbox.vacc = rgv_mulbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vf10, rgv_ctx_xfbox.vf6, RGV_FX);           rgv_ctx_xfbox.vacc = rgv_maddbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf11, rgv_ctx_xfbox.vf6, RGV_FY);           rgv_ctx_xfbox.vacc = rgv_maddbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf12, rgv_ctx_xfbox.vf6, RGV_FZ); } while (0);
    rgv_ctx_xfbox.vf7 = rgv_maddbc(rgv_ctx_xfbox.vf7, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf13, RGV_VF0, RGV_FW);
    rgv_ctx_xfbox.vf10 = rgv_mulbc(rgv_ctx_xfbox.vf10, RGV_XYZW, rgv_ctx_xfbox.vf10, rgv_ctx_xfbox.vf5, RGV_FX);
    rgv_ctx_xfbox.vf11 = rgv_mulbc(rgv_ctx_xfbox.vf11, RGV_XYZW, rgv_ctx_xfbox.vf11, rgv_ctx_xfbox.vf5, RGV_FY);
    rgv_ctx_xfbox.vf12 = rgv_mulbc(rgv_ctx_xfbox.vf12, RGV_XYZW, rgv_ctx_xfbox.vf12, rgv_ctx_xfbox.vf5, RGV_FZ);
}
