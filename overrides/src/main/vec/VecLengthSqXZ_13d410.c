/* rg-override: replaces game/src/main/vec/VecLengthSqXZ_13d410.c sha256 a3a48024d6edba1d227e160c7f4720ba187fea954eb09e613c89b310d753dcd9
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

f32 VecLengthSqXZ_13d410(const void *v)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf7 = 0;
    vf4 = rgv_ld((char *)(v)); /* lqc2       $vf4, 0x0($4) */
    vf4 = rgv_mul(vf4, RGV_XYZ, vf4, vf4); /* vmul.xyz   $vf4, $vf4, $vf4 */
    vf5 = rgv_rot(vf5, RGV_XY, vf4); /* vmr32.xy   $vf5, $vf4 */
    vf6 = rgv_rot(vf6, RGV_X, vf5); /* vmr32.x    $vf6, $vf5 */
    vf7 = rgv_add(vf7, RGV_X, vf4, vf6); /* vadd.x     $vf7, $vf4, $vf6 */
    /* qmfc2.ni   $2, $vf7 */
    /* mtc1       $2, $f0 */
    /* nop */
    return rgv_f(vf7, 0); /* qmfc2 $2, vf7; mtc1 $2, $f0 (lane x) */
}
