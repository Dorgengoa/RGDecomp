/* rg-override: replaces game/src/main/vec/VecTriCross_13de70.c sha256 4503a0deb602f6648c534cc31ff90f268eb5f5711ee56db95f8431d46691268f
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void VecTriCross_13de70(void *d, const void *a, const void *b, const void *c)
{  rg_u128 vf10 = 0; rg_u128 vf11 = 0; rg_u128 vf12 = 0; rg_u128 vf15 = 0; rg_u128 vf16 = 0; rg_u128 vf17 = 0; rg_u128 vacc = 0;
    vf15 = rgv_ld((char *)(a)); /* lqc2       $vf15, 0x0($5) */
    vf16 = rgv_ld((char *)(b)); /* lqc2       $vf16, 0x0($6) */
    vf17 = rgv_ld((char *)(c)); /* lqc2       $vf17, 0x0($7) */
    vf10 = rgv_sub(vf10, RGV_XYZW, vf16, vf15); /* vsub.xyzw  $vf10, $vf16, $vf15 */
    vf11 = rgv_sub(vf11, RGV_XYZW, vf17, vf15); /* vsub.xyzw  $vf11, $vf17, $vf15 */
    vacc = rgv_opmula(vacc, vf10, vf11); /* vopmula.xyz $ACC, $vf10, $vf11 */
    vf12 = rgv_opmsub(vf12, vacc, vf11, vf10); /* vopmsub.xyz $vf12, $vf11, $vf10 */
    rgv_st((char *)(d), vf12); /* sqc2      $vf12, 0x0($4) */
}
