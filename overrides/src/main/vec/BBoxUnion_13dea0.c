/* rg-override: replaces game/src/main/vec/BBoxUnion_13dea0.c sha256 8a76821561c4c9ee47c454cd18aed078597eed8fadd302a3cf9366653b395b5c
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void BBoxUnion_13dea0(void *a, const void *b)
{  rg_u128 vf15 = 0; rg_u128 vf16 = 0; rg_u128 vf17 = 0; rg_u128 vf18 = 0; rg_u128 vf20 = 0; rg_u128 vf21 = 0;
    vf15 = rgv_ld((char *)(a)); /* lqc2       $vf15, 0x0($4) */
    vf16 = rgv_ld((char *)(a) + 0x10); /* lqc2       $vf16, 0x10($4) */
    vf17 = rgv_ld((char *)(b)); /* lqc2       $vf17, 0x0($5) */
    vf18 = rgv_ld((char *)(b) + 0x10); /* lqc2       $vf18, 0x10($5) */
    vf20 = rgv_max(vf20, RGV_XYZW, vf15, vf16); /* vmax.xyzw  $vf20, $vf15, $vf16 */
    vf21 = rgv_min(vf21, RGV_XYZW, vf15, vf16); /* vmini.xyzw $vf21, $vf15, $vf16 */
    vf20 = rgv_max(vf20, RGV_XYZW, vf20, vf17); /* vmax.xyzw  $vf20, $vf20, $vf17 */
    vf21 = rgv_min(vf21, RGV_XYZW, vf21, vf17); /* vmini.xyzw $vf21, $vf21, $vf17 */
    vf20 = rgv_max(vf20, RGV_XYZW, vf20, vf18); /* vmax.xyzw  $vf20, $vf20, $vf18 */
    vf21 = rgv_min(vf21, RGV_XYZW, vf21, vf18); /* vmini.xyzw $vf21, $vf21, $vf18 */
    rgv_st((char *)(a), vf20); /* sqc2       $vf20, 0x0($4) */
    rgv_st((char *)(a) + 0x10, vf21); /* sqc2      $vf21, 0x10($4) */
}
