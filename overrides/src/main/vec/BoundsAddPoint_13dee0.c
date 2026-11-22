/* rg-override: replaces game/src/main/vec/BoundsAddPoint_13dee0.c sha256 ce0a83179d1ccbf7ed62ee679806378dccb10db520f938ba8c394edd155c7ce2
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void BoundsAddPoint_13dee0(void *mx, void *mn, const void *p)
{  rg_u128 vf15 = 0; rg_u128 vf16 = 0; rg_u128 vf17 = 0;
    vf15 = rgv_ld((char *)(mx)); /* lqc2       $vf15, 0x0($4) */
    vf16 = rgv_ld((char *)(mn)); /* lqc2       $vf16, 0x0($5) */
    vf17 = rgv_ld((char *)(p)); /* lqc2       $vf17, 0x0($6) */
    vf15 = rgv_max(vf15, RGV_XYZW, vf15, vf17); /* vmax.xyzw  $vf15, $vf15, $vf17 */
    vf16 = rgv_min(vf16, RGV_XYZW, vf16, vf17); /* vmini.xyzw $vf16, $vf16, $vf17 */
    rgv_st((char *)(mx), vf15); /* sqc2       $vf15, 0x0($4) */
    rgv_st((char *)(mn), vf16); /* sqc2      $vf16, 0x0($5) */
}
