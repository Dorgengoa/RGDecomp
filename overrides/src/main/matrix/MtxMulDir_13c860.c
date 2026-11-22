/* rg-override: replaces game/src/main/matrix/MtxMulDir_13c860.c sha256 48e01276ceee7656c5f34e278af828452f1c6ee1fb3774607fd56ee38a2ae1cb
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void MtxMulDir_13c860(void *d, const void *m, const void *v)
{  rg_u128 vf10 = 0; rg_u128 vf11 = 0; rg_u128 vf12 = 0; rg_u128 vf16 = 0; rg_u128 vf17 = 0; rg_u128 vacc = 0;
    vf16 = rgv_ld((char *)(v)); /* lqc2       $vf16, 0x0($6) */
    vf10 = rgv_ld((char *)(m)); /* lqc2       $vf10, 0x0($5) */
    vf11 = rgv_ld((char *)(m) + 0x10); /* lqc2       $vf11, 0x10($5) */
    vf12 = rgv_ld((char *)(m) + 0x20); /* lqc2       $vf12, 0x20($5) */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf10, vf16, RGV_FX); /* vmulax.xyzw $ACC, $vf10, $vf16x */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf11, vf16, RGV_FY); /* vmadday.xyzw $ACC, $vf11, $vf16y */
    vf17 = rgv_maddbc(vf17, RGV_XYZW, vacc, vf12, vf16, RGV_FZ); /* vmaddz.xyzw $vf17, $vf12, $vf16z */
    rgv_st((char *)(d), vf17); /* sqc2      $vf17, 0x0($4) */
}
