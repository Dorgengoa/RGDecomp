/* rg-override: replaces game/src/main/vec/VecMin_13df90.c sha256 daf2c0dd4db9ec478cabe424b2c7151e5fa769907b5fa3a21b1a30e80213a607
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void VecMin_13df90(void *d, const void *a, const void *b)
{  rg_u128 vf15 = 0; rg_u128 vf16 = 0; rg_u128 vf18 = 0;
    vf15 = rgv_ld((char *)(a)); /* lqc2       $vf15, 0x0($5) */
    vf16 = rgv_ld((char *)(b)); /* lqc2       $vf16, 0x0($6) */
    vf18 = rgv_min(vf18, RGV_XYZW, vf15, vf16); /* vmini.xyzw $vf18, $vf15, $vf16 */
    rgv_st((char *)(d), vf18); /* sqc2      $vf18, 0x0($4) */
}
