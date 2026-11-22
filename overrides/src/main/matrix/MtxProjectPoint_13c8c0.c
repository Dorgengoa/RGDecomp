/* rg-override: replaces game/src/main/matrix/MtxProjectPoint_13c8c0.c sha256 039669e379332a2181c117bf6f1cdd10c1dc5cf05ef9639c83358fb999ba920b
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void MtxProjectPoint_13c8c0(void *d, const void *m, const void *v)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf7 = 0; rg_u128 vf8 = 0; rg_u128 vf9 = 0; rg_u128 vacc = 0; float vq = 0.0f;
    vf4 = rgv_ld((char *)(m)); /* lqc2       $vf4, 0x0($5) */
    vf5 = rgv_ld((char *)(m) + 0x10); /* lqc2       $vf5, 0x10($5) */
    vf6 = rgv_ld((char *)(m) + 0x20); /* lqc2       $vf6, 0x20($5) */
    vf7 = rgv_ld((char *)(m) + 0x30); /* lqc2       $vf7, 0x30($5) */
    vf8 = rgv_ld((char *)(v)); /* lqc2       $vf8, 0x0($6) */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf4, vf8, RGV_FX); /* vmulax.xyzw $ACC, $vf4, $vf8x */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf5, vf8, RGV_FY); /* vmadday.xyzw $ACC, $vf5, $vf8y */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf6, vf8, RGV_FZ); /* vmaddaz.xyzw $ACC, $vf6, $vf8z */
    vf9 = rgv_maddbc(vf9, RGV_XYZW, vacc, vf7, vf8, RGV_FW); /* vmaddw.xyzw $vf9, $vf7, $vf8w */
    vq = rgv_div(RGV_VF0, RGV_FW, vf9, RGV_FW); /* vdiv       $Q, $vf0w, $vf9w */
    /* vwaitq */
    vf9 = rgv_muls(vf9, RGV_XYZ, vf9, vq); /* vmulq.xyz  $vf9, $vf9, $Q */
    rgv_st((char *)(d), vf9); /* sqc2      $vf9, 0x0($4) */
}
