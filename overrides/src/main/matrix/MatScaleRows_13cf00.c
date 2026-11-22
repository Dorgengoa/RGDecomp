/* rg-override: replaces game/src/main/matrix/MatScaleRows_13cf00.c sha256 d356e4a9909688f48f0bc145b7ae07f0d4ffab310a5dd7822ead273eb839ca41
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void MatScaleRows_13cf00(void *d, const void *s, const void *scale)
{  rg_u128 vf1 = 0; rg_u128 vf2 = 0; rg_u128 vf3 = 0; rg_u128 vf4 = 0; rg_u128 vf10 = 0;
    vf10 = rgv_ld((char *)(scale)); /* lqc2       $vf10, 0x0($6) */
    vf1 = rgv_ld((char *)(s)); /* lqc2       $vf1, 0x0($5) */
    vf2 = rgv_ld((char *)(s) + 0x10); /* lqc2       $vf2, 0x10($5) */
    vf3 = rgv_ld((char *)(s) + 0x20); /* lqc2       $vf3, 0x20($5) */
    vf4 = rgv_ld((char *)(s) + 0x30); /* lqc2       $vf4, 0x30($5) */
    vf1 = rgv_mulbc(vf1, RGV_XYZW, vf1, vf10, RGV_FX); /* vmulx.xyzw $vf1, $vf1, $vf10x */
    vf2 = rgv_mulbc(vf2, RGV_XYZW, vf2, vf10, RGV_FY); /* vmuly.xyzw $vf2, $vf2, $vf10y */
    vf3 = rgv_mulbc(vf3, RGV_XYZW, vf3, vf10, RGV_FZ); /* vmulz.xyzw $vf3, $vf3, $vf10z */
    rgv_st((char *)(d), vf1); /* sqc2       $vf1, 0x0($4) */
    rgv_st((char *)(d) + 0x10, vf2); /* sqc2       $vf2, 0x10($4) */
    rgv_st((char *)(d) + 0x20, vf3); /* sqc2       $vf3, 0x20($4) */
    rgv_st((char *)(d) + 0x30, vf4); /* sqc2      $vf4, 0x30($4) */
}
