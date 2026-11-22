/* rg-override: replaces game/src/main/matrix/MtxInverse_13cf40.c sha256 8ecd3e9c3587531c7438c7e0079fd16eb01cc4002793610b2973cb77d2e09ac5
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void MtxInverse_13cf40(void *d, const void *s)
{  rg_u128 vf1 = 0; rg_u128 vf2 = 0; rg_u128 vf3 = 0; rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf7 = 0; rg_u128 vf8 = 0; rg_u128 vf10 = 0; rg_u128 vf11 = 0; rg_u128 vf12 = 0; rg_u128 vf15 = 0; rg_u128 vacc = 0; float vq = 0.0f;
    vf1 = rgv_ld((char *)(s)); /* lqc2       $vf1, 0x0($5) */
    vf2 = rgv_ld((char *)(s) + 0x10); /* lqc2       $vf2, 0x10($5) */
    vf3 = rgv_ld((char *)(s) + 0x20); /* lqc2       $vf3, 0x20($5) */
    vf4 = rgv_ld((char *)(s) + 0x30); /* lqc2       $vf4, 0x30($5) */
    vf5 = rgv_sub(vf5, RGV_XYZW, vf5, vf5); /* vsub.xyzw  $vf5, $vf5, $vf5 */
    vf6 = rgv_sub(vf6, RGV_XYZW, vf6, vf6); /* vsub.xyzw  $vf6, $vf6, $vf6 */
    vf7 = rgv_sub(vf7, RGV_XYZW, vf7, vf7); /* vsub.xyzw  $vf7, $vf7, $vf7 */
    vf8 = rgv_addbc(vf8, RGV_XYZW, RGV_VF0, RGV_VF0, RGV_FX); /* vaddx.xyzw $vf8, $vf0, $vf0x */
    vacc = rgv_opmula(vacc, vf2, vf3); /* vopmula.xyz $ACC, $vf2, $vf3 */
    vf10 = rgv_opmsub(vf10, vacc, vf3, vf2); /* vopmsub.xyz $vf10, $vf3, $vf2 */
    vacc = rgv_opmula(vacc, vf3, vf1); /* vopmula.xyz $ACC, $vf3, $vf1 */
    vf11 = rgv_opmsub(vf11, vacc, vf1, vf3); /* vopmsub.xyz $vf11, $vf1, $vf3 */
    vacc = rgv_opmula(vacc, vf1, vf2); /* vopmula.xyz $ACC, $vf1, $vf2 */
    vf12 = rgv_opmsub(vf12, vacc, vf2, vf1); /* vopmsub.xyz $vf12, $vf2, $vf1 */
    vf15 = rgv_mul(vf15, RGV_XYZ, vf10, vf1); /* vmul.xyz   $vf15, $vf10, $vf1 */
    vf5 = rgv_addbc(vf5, RGV_X, RGV_VF0, vf10, RGV_FX); /* vaddx.x    $vf5, $vf0, $vf10x */
    vf6 = rgv_addbc(vf6, RGV_X, RGV_VF0, vf10, RGV_FY); /* vaddy.x    $vf6, $vf0, $vf10y */
    vf7 = rgv_addbc(vf7, RGV_X, RGV_VF0, vf10, RGV_FZ); /* vaddz.x    $vf7, $vf0, $vf10z */
    vf15 = rgv_addbc(vf15, RGV_X, vf15, vf15, RGV_FY); /* vaddy.x    $vf15, $vf15, $vf15y */
    vf5 = rgv_addbc(vf5, RGV_Y, RGV_VF0, vf11, RGV_FX); /* vaddx.y    $vf5, $vf0, $vf11x */
    vf6 = rgv_addbc(vf6, RGV_Y, RGV_VF0, vf11, RGV_FY); /* vaddy.y    $vf6, $vf0, $vf11y */
    vf7 = rgv_addbc(vf7, RGV_Y, RGV_VF0, vf11, RGV_FZ); /* vaddz.y    $vf7, $vf0, $vf11z */
    vf15 = rgv_addbc(vf15, RGV_X, vf15, vf15, RGV_FZ); /* vaddz.x    $vf15, $vf15, $vf15z */
    vf5 = rgv_addbc(vf5, RGV_Z, RGV_VF0, vf12, RGV_FX); /* vaddx.z    $vf5, $vf0, $vf12x */
    vf6 = rgv_addbc(vf6, RGV_Z, RGV_VF0, vf12, RGV_FY); /* vaddy.z    $vf6, $vf0, $vf12y */
    vf7 = rgv_addbc(vf7, RGV_Z, RGV_VF0, vf12, RGV_FZ); /* vaddz.z    $vf7, $vf0, $vf12z */
    vq = rgv_div(RGV_VF0, RGV_FW, vf15, RGV_FX); /* vdiv       $Q, $vf0w, $vf15x */
    /* vwaitq */
    vf5 = rgv_muls(vf5, RGV_XYZ, vf5, vq); /* vmulq.xyz  $vf5, $vf5, $Q */
    vf6 = rgv_muls(vf6, RGV_XYZ, vf6, vq); /* vmulq.xyz  $vf6, $vf6, $Q */
    vf7 = rgv_muls(vf7, RGV_XYZ, vf7, vq); /* vmulq.xyz  $vf7, $vf7, $Q */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf5, vf4, RGV_FX); /* vmulax.xyzw $ACC, $vf5, $vf4x */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf6, vf4, RGV_FY); /* vmadday.xyzw $ACC, $vf6, $vf4y */
    vf8 = rgv_maddbc(vf8, RGV_XYZW, vacc, vf7, vf4, RGV_FZ); /* vmaddz.xyzw $vf8, $vf7, $vf4z */
    vf8 = rgv_sub(vf8, RGV_XYZ, RGV_VF0, vf8); /* vsub.xyz   $vf8, $vf0, $vf8 */
    vf8 = rgv_addbc(vf8, RGV_W, RGV_VF0, RGV_VF0, RGV_FX); /* vaddx.w    $vf8, $vf0, $vf0x */
    rgv_st((char *)(d), vf5); /* sqc2       $vf5, 0x0($4) */
    rgv_st((char *)(d) + 0x10, vf6); /* sqc2       $vf6, 0x10($4) */
    rgv_st((char *)(d) + 0x20, vf7); /* sqc2       $vf7, 0x20($4) */
    rgv_st((char *)(d) + 0x30, vf8); /* sqc2      $vf8, 0x30($4) */
}
