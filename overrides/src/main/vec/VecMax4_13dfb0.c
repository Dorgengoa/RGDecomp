/* rg-override: replaces game/src/main/vec/VecMax4_13dfb0.c sha256 09f3e468fb6d72c85cb41fccffb35227ff04867feb6357c4c3d98b5be2365bf4
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void VecMax4_13dfb0(void *d, const void *a, const void *b, const void *c, const void *e)
{  rg_u128 vf15 = 0; rg_u128 vf16 = 0; rg_u128 vf17 = 0; rg_u128 vf18 = 0; rg_u128 vf20 = 0;
    vf15 = rgv_ld((char *)(a)); /* lqc2       $vf15, 0x0($5) */
    vf16 = rgv_ld((char *)(b)); /* lqc2       $vf16, 0x0($6) */
    vf17 = rgv_ld((char *)(c)); /* lqc2       $vf17, 0x0($7) */
    vf18 = rgv_ld((char *)(e)); /* lqc2       $vf18, 0x0($8) */
    vf20 = rgv_max(vf20, RGV_XYZW, vf15, vf16); /* vmax.xyzw  $vf20, $vf15, $vf16 */
    vf20 = rgv_max(vf20, RGV_XYZW, vf20, vf17); /* vmax.xyzw  $vf20, $vf20, $vf17 */
    vf20 = rgv_max(vf20, RGV_XYZW, vf20, vf18); /* vmax.xyzw  $vf20, $vf20, $vf18 */
    rgv_st((char *)(d), vf20); /* sqc2      $vf20, 0x0($4) */
}
