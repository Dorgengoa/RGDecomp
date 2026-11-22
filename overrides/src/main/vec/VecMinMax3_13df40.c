/* rg-override: replaces game/src/main/vec/VecMinMax3_13df40.c sha256 da3e7fa40aa526ec14f01e62ed3dfbfda484c03240b0a2018e588cc3b143d2ee
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void VecMinMax3_13df40(void *mx, void *mn, const void *a, const void *b, const void *c)
{  rg_u128 vf15 = 0; rg_u128 vf16 = 0; rg_u128 vf17 = 0; rg_u128 vf18 = 0; rg_u128 vf19 = 0; rg_u128 vf20 = 0; rg_u128 vf21 = 0;
    vf15 = rgv_ld((char *)(a)); /* lqc2       $vf15, 0x0($6) */
    vf16 = rgv_ld((char *)(b)); /* lqc2       $vf16, 0x0($7) */
    vf17 = rgv_ld((char *)(c)); /* lqc2       $vf17, 0x0($8) */
    vf18 = rgv_max(vf18, RGV_XYZW, vf15, vf16); /* vmax.xyzw  $vf18, $vf15, $vf16 */
    vf20 = rgv_min(vf20, RGV_XYZW, vf15, vf16); /* vmini.xyzw $vf20, $vf15, $vf16 */
    vf19 = rgv_max(vf19, RGV_XYZW, vf18, vf17); /* vmax.xyzw  $vf19, $vf18, $vf17 */
    vf21 = rgv_min(vf21, RGV_XYZW, vf20, vf17); /* vmini.xyzw $vf21, $vf20, $vf17 */
    rgv_st((char *)(mx), vf19); /* sqc2       $vf19, 0x0($4) */
    rgv_st((char *)(mn), vf21); /* sqc2      $vf21, 0x0($5) */
}
