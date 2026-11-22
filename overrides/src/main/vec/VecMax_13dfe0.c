/* rg-override: replaces game/src/main/vec/VecMax_13dfe0.c sha256 ddba9e3a878c571ff3efc7a8372e154a147a921d2a3585538922519819581df0
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void VecMax_13dfe0(void *d, const void *a, const void *b)
{  rg_u128 vf15 = 0; rg_u128 vf16 = 0; rg_u128 vf18 = 0;
    vf15 = rgv_ld((char *)(a)); /* lqc2       $vf15, 0x0($5) */
    vf16 = rgv_ld((char *)(b)); /* lqc2       $vf16, 0x0($6) */
    vf18 = rgv_max(vf18, RGV_XYZW, vf15, vf16); /* vmax.xyzw  $vf18, $vf15, $vf16 */
    rgv_st((char *)(d), vf18); /* sqc2      $vf18, 0x0($4) */
}
