/* rg-override: replaces game/src/main/vec/VecDistSq_13d360.c sha256 1709e27449fd03ff1b59e6e5398affd01c3b686d1635a2f5a2cf45f4694e6cc3
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

f32 VecDistSq_13d360(const void *a, const void *b)
{  rg_u128 vf2 = 0; rg_u128 vf3 = 0; rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf7 = 0;
    vf2 = rgv_ld((char *)(a)); /* lqc2       $vf2, 0x0($4) */
    vf3 = rgv_ld((char *)(b)); /* lqc2       $vf3, 0x0($5) */
    vf4 = rgv_sub(vf4, RGV_XYZ, vf3, vf2); /* vsub.xyz   $vf4, $vf3, $vf2 */
    vf4 = rgv_mul(vf4, RGV_XYZ, vf4, vf4); /* vmul.xyz   $vf4, $vf4, $vf4 */
    vf5 = rgv_rot(vf5, RGV_XY, vf4); /* vmr32.xy   $vf5, $vf4 */
    vf6 = rgv_rot(vf6, RGV_X, vf5); /* vmr32.x    $vf6, $vf5 */
    vf7 = rgv_add(vf7, RGV_X, vf4, vf5); /* vadd.x     $vf7, $vf4, $vf5 */
    vf5 = rgv_add(vf5, RGV_X, vf6, vf7); /* vadd.x     $vf5, $vf6, $vf7 */
    /* qmfc2.ni   $2, $vf5 */
    /* mtc1       $2, $f0 */
    /* nop */
    return rgv_f(vf5, 0); /* qmfc2 $2, vf5; mtc1 $2, $f0 (lane x) */
}
