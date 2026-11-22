/* rg-override: replaces game/src/main/vec/Vu0InnerProduct_13bd60.c sha256 a7b24a77e1c26a1d7071f1ff7ea375be61e95872149ab97acb3a27bfb8d5434d
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

f32 Vu0InnerProduct_13bd60(const void *a, const void *b)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0;
    vf4 = rgv_ld((char *)(a)); /* lqc2      vf4, 0x0($4) */
    vf5 = rgv_ld((char *)(b)); /* lqc2      vf5, 0x0($5) */
    vf5 = rgv_mul(vf5, RGV_XYZ, vf4, vf5); /* vmul.xyz  vf5, vf4, vf5 */
    vf5 = rgv_addbc(vf5, RGV_X, vf5, vf5, RGV_FY); /* vaddy.x   vf5, vf5, vf5y */
    vf5 = rgv_addbc(vf5, RGV_X, vf5, vf5, RGV_FZ); /* vaddz.x   vf5, vf5, vf5z */
    /* qmfc2.ni  $2, vf5 */
    /* mtc1      $2, $f0 */
    return rgv_f(vf5, 0); /* qmfc2 $2, vf5; mtc1 $2, $f0 (lane x) */
}
