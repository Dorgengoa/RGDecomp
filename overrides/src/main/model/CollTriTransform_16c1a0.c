/* rg-override: replaces game/src/main/model/CollTriTransform_16c1a0.c sha256 e14308538d4806ab8b246ffb3eebd417356d66e234d0a919b47986b5f7c22fce
 * why: cross-file VU0 register protocol (reads vf10-13 left by CollFrameTreeCollectTris_16bfb0); with RG_VU0_LOCAL the file
 * shares the named context `colltri` (port/vu0_ctx.h, docs/NATIVE-CPU.md); otherwise verbatim */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "port/vmath_ctx.h" /* the colltri protocol's shared values (was the named context colltri) */
/* rgp:protos */
#define RGP_SELF_CollTriTransform_16c1a0 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */

/* VU0 leaf: transform three points m[0..2] by the matrix the caller left in
 * vf10..vf13, store them to m[0], b, c, and store the cross product
 * (p1-p0) x (p2-p0) of the transformed points to n (triangle normal).
 * mwcc intrinsics on file-scope register bindings; only the ACC-destination
 * ops are SDK macros (Vu0MulMatrixAccR, Vu0OuterProductAcc in libvu0.h).
 * The empty `if (m)` launder is a zero-word block split that keeps the sqc2s
 * after the vsubs, as the original asm block did. */

#pragma vu0_mmi_reg_binding on

typedef rg_u128 u128_16c1a0;

typedef u128_16c1a0 __attribute__((aligned(4))) rgvb_v13_16c1a0_t; /* rg:vu0bind vf13 */
/* #define v13_16c1a0 RG_VU0_BIND_VF(13, rgvb_v13_16c1a0_t)  (rg:vu0plain: a local of each function) */

typedef u128_16c1a0 __attribute__((aligned(4))) rgvb_v16_16c1a0_t; /* rg:vu0bind vf16 */
/* #define v16_16c1a0 RG_VU0_BIND_VF(16, rgvb_v16_16c1a0_t)  (rg:vu0plain: a local of each function) */

typedef u128_16c1a0 __attribute__((aligned(4))) rgvb_v17_16c1a0_t; /* rg:vu0bind vf17 */
/* #define v17_16c1a0 RG_VU0_BIND_VF(17, rgvb_v17_16c1a0_t)  (rg:vu0plain: a local of each function) */

typedef u128_16c1a0 __attribute__((aligned(4))) rgvb_v18_16c1a0_t; /* rg:vu0bind vf18 */
/* #define v18_16c1a0 RG_VU0_BIND_VF(18, rgvb_v18_16c1a0_t)  (rg:vu0plain: a local of each function) */

typedef u128_16c1a0 __attribute__((aligned(4))) rgvb_v20_16c1a0_t; /* rg:vu0bind vf20 */
/* #define v20_16c1a0 RG_VU0_BIND_VF(20, rgvb_v20_16c1a0_t)  (rg:vu0plain: a local of each function) */

typedef u128_16c1a0 __attribute__((aligned(4))) rgvb_v21_16c1a0_t; /* rg:vu0bind vf21 */
/* #define v21_16c1a0 RG_VU0_BIND_VF(21, rgvb_v21_16c1a0_t)  (rg:vu0plain: a local of each function) */

typedef u128_16c1a0 __attribute__((aligned(4))) rgvb_v22_16c1a0_t; /* rg:vu0bind vf22 */
/* #define v22_16c1a0 RG_VU0_BIND_VF(22, rgvb_v22_16c1a0_t)  (rg:vu0plain: a local of each function) */

typedef u128_16c1a0 __attribute__((aligned(4))) rgvb_acc_16c1a0_t; /* rg:vu0bind ACC */
/* #define acc_16c1a0 RG_VU0_BIND_ACC(rgvb_acc_16c1a0_t)  (rg:vu0plain: a local of each function) */


void CollTriTransform_16c1a0(u128_16c1a0 *m, u128_16c1a0 *b, u128_16c1a0 *c, u128_16c1a0 *n)
{
    rgv_ctx_colltri.vf16 = m[0];
    rgv_ctx_colltri.vf17 = m[1];
    rgv_ctx_colltri.vf18 = m[2];
    do { rgv_ctx_colltri.vacc = rgv_mulbc(rgv_ctx_colltri.vacc, RGV_XYZW, rgv_ctx_colltri.vf10, rgv_ctx_colltri.vf16, RGV_FX);           rgv_ctx_colltri.vacc = rgv_maddbc(rgv_ctx_colltri.vacc, RGV_XYZW, rgv_ctx_colltri.vacc, rgv_ctx_colltri.vf11, rgv_ctx_colltri.vf16, RGV_FY);           rgv_ctx_colltri.vacc = rgv_maddbc(rgv_ctx_colltri.vacc, RGV_XYZW, rgv_ctx_colltri.vacc, rgv_ctx_colltri.vf12, rgv_ctx_colltri.vf16, RGV_FZ); } while (0);
    rgv_ctx_colltri.vf16 = rgv_maddbc(rgv_ctx_colltri.vf16, RGV_XYZW, rgv_ctx_colltri.vacc, rgv_ctx_colltri.vf13, rgv_ctx_colltri.vf16, RGV_FW);
    do { rgv_ctx_colltri.vacc = rgv_mulbc(rgv_ctx_colltri.vacc, RGV_XYZW, rgv_ctx_colltri.vf10, rgv_ctx_colltri.vf17, RGV_FX);           rgv_ctx_colltri.vacc = rgv_maddbc(rgv_ctx_colltri.vacc, RGV_XYZW, rgv_ctx_colltri.vacc, rgv_ctx_colltri.vf11, rgv_ctx_colltri.vf17, RGV_FY);           rgv_ctx_colltri.vacc = rgv_maddbc(rgv_ctx_colltri.vacc, RGV_XYZW, rgv_ctx_colltri.vacc, rgv_ctx_colltri.vf12, rgv_ctx_colltri.vf17, RGV_FZ); } while (0);
    rgv_ctx_colltri.vf17 = rgv_maddbc(rgv_ctx_colltri.vf17, RGV_XYZW, rgv_ctx_colltri.vacc, rgv_ctx_colltri.vf13, rgv_ctx_colltri.vf17, RGV_FW);
    do { rgv_ctx_colltri.vacc = rgv_mulbc(rgv_ctx_colltri.vacc, RGV_XYZW, rgv_ctx_colltri.vf10, rgv_ctx_colltri.vf18, RGV_FX);           rgv_ctx_colltri.vacc = rgv_maddbc(rgv_ctx_colltri.vacc, RGV_XYZW, rgv_ctx_colltri.vacc, rgv_ctx_colltri.vf11, rgv_ctx_colltri.vf18, RGV_FY);           rgv_ctx_colltri.vacc = rgv_maddbc(rgv_ctx_colltri.vacc, RGV_XYZW, rgv_ctx_colltri.vacc, rgv_ctx_colltri.vf12, rgv_ctx_colltri.vf18, RGV_FZ); } while (0);
    rgv_ctx_colltri.vf18 = rgv_maddbc(rgv_ctx_colltri.vf18, RGV_XYZW, rgv_ctx_colltri.vacc, rgv_ctx_colltri.vf13, rgv_ctx_colltri.vf18, RGV_FW);
    rgv_ctx_colltri.vf20 = rgv_sub(rgv_ctx_colltri.vf20, RGV_XYZW, rgv_ctx_colltri.vf17, rgv_ctx_colltri.vf16);
    rgv_ctx_colltri.vf21 = rgv_sub(rgv_ctx_colltri.vf21, RGV_XYZW, rgv_ctx_colltri.vf18, rgv_ctx_colltri.vf16);
    if (m) {
        m = (u128_16c1a0 *)(s32)(u32)m;
    }
    m[0] = rgv_ctx_colltri.vf16;
    *b = rgv_ctx_colltri.vf17;
    *c = rgv_ctx_colltri.vf18;
    ((void)0);
    rgv_ctx_colltri.vacc = rgv_opmula(rgv_ctx_colltri.vacc, rgv_ctx_colltri.vf20, rgv_ctx_colltri.vf21);
    rgv_ctx_colltri.vf22 = rgv_opmsub(rgv_ctx_colltri.vf22, rgv_ctx_colltri.vacc, rgv_ctx_colltri.vf21, rgv_ctx_colltri.vf20);
    *n = rgv_ctx_colltri.vf22;
}
