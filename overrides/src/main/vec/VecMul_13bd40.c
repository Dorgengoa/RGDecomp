/* rg-override: replaces game/src/main/vec/VecMul_13bd40.c sha256 bc013cbbbaa0407c7eeb8a6dc7a49d3082fb703b1fabcd973c6c4d728a94e550
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void VecMul_13bd40(void *d, const void *a, const void *b)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0;
    vf4 = rgv_ld((char *)(a)); /* lqc2      vf4, 0x0($5) */
    vf5 = rgv_ld((char *)(b)); /* lqc2      vf5, 0x0($6) */
    vf6 = rgv_mul(vf6, RGV_XYZW, vf4, vf5); /* vmul.xyzw vf6, vf4, vf5 */
    rgv_st((char *)(d), vf6); /* sqc2      vf6, 0x0($4) */
}
