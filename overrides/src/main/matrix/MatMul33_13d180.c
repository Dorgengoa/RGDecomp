/* rg-override: replaces game/src/main/matrix/MatMul33_13d180.c sha256 21bff7b8172a1dfd08eb6dcac4f6f9d3def000ce50e9effcc99b7b09663226c6
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void MatMul33_13d180(void *d, const void *a, const void *b)
{  rg_u128 vf1 = 0; rg_u128 vf2 = 0; rg_u128 vf3 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf7 = 0; rg_u128 vf20 = 0; rg_u128 vf21 = 0; rg_u128 vf22 = 0; rg_u128 vacc = 0;
    vf1 = rgv_ld((char *)(a)); /* lqc2       $vf1, 0x0($5) */
    vf2 = rgv_ld((char *)(a) + 0x10); /* lqc2       $vf2, 0x10($5) */
    vf3 = rgv_ld((char *)(a) + 0x20); /* lqc2       $vf3, 0x20($5) */
    vf5 = rgv_ld((char *)(b)); /* lqc2       $vf5, 0x0($6) */
    vf6 = rgv_ld((char *)(b) + 0x10); /* lqc2       $vf6, 0x10($6) */
    vf7 = rgv_ld((char *)(b) + 0x20); /* lqc2       $vf7, 0x20($6) */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf1, vf5, RGV_FX); /* vmulax.xyzw $ACC, $vf1, $vf5x */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf2, vf5, RGV_FY); /* vmadday.xyzw $ACC, $vf2, $vf5y */
    vf20 = rgv_maddbc(vf20, RGV_XYZW, vacc, vf3, vf5, RGV_FZ); /* vmaddz.xyzw $vf20, $vf3, $vf5z */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf1, vf6, RGV_FX); /* vmulax.xyzw $ACC, $vf1, $vf6x */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf2, vf6, RGV_FY); /* vmadday.xyzw $ACC, $vf2, $vf6y */
    vf21 = rgv_maddbc(vf21, RGV_XYZW, vacc, vf3, vf6, RGV_FZ); /* vmaddz.xyzw $vf21, $vf3, $vf6z */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf1, vf7, RGV_FX); /* vmulax.xyzw $ACC, $vf1, $vf7x */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf2, vf7, RGV_FY); /* vmadday.xyzw $ACC, $vf2, $vf7y */
    vf22 = rgv_maddbc(vf22, RGV_XYZW, vacc, vf3, vf7, RGV_FZ); /* vmaddz.xyzw $vf22, $vf3, $vf7z */
    rgv_st((char *)(d), vf20); /* sqc2       $vf20, 0x0($4) */
    rgv_st((char *)(d) + 0x10, vf21); /* sqc2       $vf21, 0x10($4) */
    rgv_st((char *)(d) + 0x20, vf22); /* sqc2      $vf22, 0x20($4) */
}
