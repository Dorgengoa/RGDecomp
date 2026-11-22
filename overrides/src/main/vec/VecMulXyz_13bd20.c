/* rg-override: replaces game/src/main/vec/VecMulXyz_13bd20.c sha256 5add5e1e97e594f14d3f2ca13a58c268a288161356480acc3f5bd3d08dc2eacd
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void VecMulXyz_13bd20(void *d, const void *a, const void *b)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0;
    vf4 = rgv_ld((char *)(a)); /* lqc2       $vf4, 0x0($5) */
    vf5 = rgv_ld((char *)(b)); /* lqc2       $vf5, 0x0($6) */
    vf4 = rgv_mul(vf4, RGV_XYZ, vf4, vf5); /* vmul.xyz   $vf4, $vf4, $vf5 */
    rgv_st((char *)(d), vf4); /* sqc2      $vf4, 0x0($4) */
}
