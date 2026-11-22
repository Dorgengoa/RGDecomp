/* rg-override: replaces game/src/main/vec/VecDistance_13d3d0.c sha256 0f9bc13b15d744a735256b853e504e16a0a2917334b0448c003a8b24a7ff9589
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

f32 VecDistance_13d3d0(const void *a, const void *b)
{  rg_u128 vf2 = 0; rg_u128 vf3 = 0; rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf7 = 0; float vq = 0.0f;
    vf2 = rgv_ld((char *)(a)); /* lqc2       $vf2, 0x0($4) */
    vf3 = rgv_ld((char *)(b)); /* lqc2       $vf3, 0x0($5) */
    vf4 = rgv_sub(vf4, RGV_XYZ, vf3, vf2); /* vsub.xyz   $vf4, $vf3, $vf2 */
    vf4 = rgv_mul(vf4, RGV_XYZ, vf4, vf4); /* vmul.xyz   $vf4, $vf4, $vf4 */
    vf5 = rgv_rot(vf5, RGV_XY, vf4); /* vmr32.xy   $vf5, $vf4 */
    vf6 = rgv_rot(vf6, RGV_X, vf5); /* vmr32.x    $vf6, $vf5 */
    vf7 = rgv_add(vf7, RGV_X, vf4, vf5); /* vadd.x     $vf7, $vf4, $vf5 */
    vf5 = rgv_add(vf5, RGV_X, vf6, vf7); /* vadd.x     $vf5, $vf6, $vf7 */
    vq = rgv_sqrt(vf5, RGV_FX); /* .word      0x4A0503BD */
    /* vwaitq */
    /* cfc2.ni    $2, $vi22 */
    /* mtc1       $2, $f0 */
    /* nop */
    return vq; /* cfc2 $2, vi22 (Q); mtc1 $2, $f0 */
}
