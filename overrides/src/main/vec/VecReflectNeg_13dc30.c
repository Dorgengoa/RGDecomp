/* rg-override: replaces game/src/main/vec/VecReflectNeg_13dc30.c sha256 0965d5903d4ed495f0fc4cc2683ba0960ee4b3820c11f9ffa3dfd74274ce8a3d
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

/* out = (b - c) - (-2 * dot3(n, c - b)) * n, through two stack temps exactly as
   the listing stages it (out may alias the inputs). */
void VecReflectNeg_13dc30(const void *n, const void *b, const void *c, void *out)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 g_t0 = 0;
    u8 t0[16], t1[16];                                      /* sp+0x00, sp+0x10 */
    f32 dot, k;

    vf4 = rgv_ld(c);                                      /* lqc2 vf4, 0($6) */
    vf5 = rgv_ld(b);                                      /* lqc2 vf5, 0($5) */
    vf6 = rgv_sub(vf6, RGV_XYZW, vf4, vf5);     /* vsub.xyzw vf6, vf4, vf5 */
    rgv_st(t0, vf6);                                     /* sqc2 vf6, 0($2=sp) */
    vf4 = rgv_ld(n);                                      /* lqc2 vf4, 0($4) */
    vf5 = rgv_ld(t0);                                     /* lqc2 vf5, 0($2) */
    vf5 = rgv_mul(vf5, RGV_XYZ, vf4, vf5);      /* vmul.xyz vf5, vf4, vf5 */
    vf5 = rgv_addbc(vf5, RGV_X, vf5, vf5, RGV_FY);           /* vaddy.x vf5, vf5, vf5y */
    vf5 = rgv_addbc(vf5, RGV_X, vf5, vf5, RGV_FZ);           /* vaddz.x vf5, vf5, vf5z */
    dot = rgv_f(vf5, 0);                                /* qmfc2 $2, vf5; mtc1 $2, $f1 */
    k = -(2.0f * dot);                                      /* mul.s $f0, 2.0, $f1; neg.s $f1, $f0 */
    vf4 = rgv_ld(n);                                      /* lqc2 vf4, 0($4) */
    g_t0 = rgv_wf(g_t0, k);                                      /* mfc1 $8, $f1 */
    vf5 = g_t0;                                     /* qmtc2 $8, vf5 */
    vf6 = rgv_mulbc(vf6, RGV_XYZW, vf4, vf5, RGV_FX);        /* vmulx.xyzw vf6, vf4, vf5x */
    rgv_st(t1, vf6);                                     /* sqc2 vf6, 0($2=sp+0x10) */
    vf4 = rgv_ld(b);                                      /* lqc2 vf4, 0($5) */
    vf5 = rgv_ld(c);                                      /* lqc2 vf5, 0($6) */
    vf6 = rgv_sub(vf6, RGV_XYZW, vf4, vf5);     /* vsub.xyzw vf6, vf4, vf5 */
    rgv_st(out, vf6);                                    /* sqc2 vf6, 0($7) */
    vf4 = rgv_ld(out);                                    /* lqc2 vf4, 0($7) */
    vf5 = rgv_ld(t1);                                     /* lqc2 vf5, 0($2) */
    vf6 = rgv_sub(vf6, RGV_XYZW, vf4, vf5);     /* vsub.xyzw vf6, vf4, vf5 */
    rgv_st(out, vf6);                                    /* sqc2 vf6, 0($7) */
}
