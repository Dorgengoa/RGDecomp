/* rg-override: replaces game/src/main/vec/BoundsFrom4Points_13df00.c sha256 cc9486632b1608e222db4b36452c53b206d8490b28c4e787c334dbcccfc0ed78
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void BoundsFrom4Points_13df00(void *mx, void *mn, const void *p0, const void *p1, const void *p2, const void *p3)
{  rg_u128 vf15 = 0; rg_u128 vf16 = 0; rg_u128 vf17 = 0; rg_u128 vf18 = 0; rg_u128 vf20 = 0; rg_u128 vf21 = 0;
    vf15 = rgv_ld((char *)(p0)); /* lqc2       $vf15, 0x0($6) */
    vf16 = rgv_ld((char *)(p1)); /* lqc2       $vf16, 0x0($7) */
    vf17 = rgv_ld((char *)(p2)); /* lqc2       $vf17, 0x0($8) */
    vf18 = rgv_ld((char *)(p3)); /* lqc2       $vf18, 0x0($9) */
    vf20 = rgv_max(vf20, RGV_XYZW, vf15, vf16); /* vmax.xyzw  $vf20, $vf15, $vf16 */
    vf21 = rgv_min(vf21, RGV_XYZW, vf15, vf16); /* vmini.xyzw $vf21, $vf15, $vf16 */
    vf20 = rgv_max(vf20, RGV_XYZW, vf20, vf17); /* vmax.xyzw  $vf20, $vf20, $vf17 */
    vf21 = rgv_min(vf21, RGV_XYZW, vf21, vf17); /* vmini.xyzw $vf21, $vf21, $vf17 */
    vf20 = rgv_max(vf20, RGV_XYZW, vf20, vf18); /* vmax.xyzw  $vf20, $vf20, $vf18 */
    vf21 = rgv_min(vf21, RGV_XYZW, vf21, vf18); /* vmini.xyzw $vf21, $vf21, $vf18 */
    rgv_st((char *)(mx), vf20); /* sqc2       $vf20, 0x0($4) */
    rgv_st((char *)(mn), vf21); /* sqc2      $vf21, 0x0($5) */
}
