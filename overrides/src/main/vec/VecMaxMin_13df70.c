/* rg-override: replaces game/src/main/vec/VecMaxMin_13df70.c sha256 57a1caf3ae31c036e1c34ec2232e675f0299a6d6075a759d6c0d675fcf6dcdd7
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void VecMaxMin_13df70(void *mx, void *mn, const void *a, const void *b)
{  rg_u128 vf15 = 0; rg_u128 vf16 = 0; rg_u128 vf18 = 0; rg_u128 vf20 = 0;
    vf15 = rgv_ld((char *)(a)); /* lqc2       $vf15, 0x0($6) */
    vf16 = rgv_ld((char *)(b)); /* lqc2       $vf16, 0x0($7) */
    vf18 = rgv_max(vf18, RGV_XYZW, vf15, vf16); /* vmax.xyzw  $vf18, $vf15, $vf16 */
    vf20 = rgv_min(vf20, RGV_XYZW, vf15, vf16); /* vmini.xyzw $vf20, $vf15, $vf16 */
    rgv_st((char *)(mx), vf18); /* sqc2       $vf18, 0x0($4) */
    rgv_st((char *)(mn), vf20); /* sqc2      $vf20, 0x0($5) */
}
