/* rg-override: replaces game/src/main/vec/VecLengthXZ_13d470.c sha256 35ee58b40d4c552ceea8396e68ec8bdfe25d324c41c91281a8eded2ea736f41f
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

f32 VecLengthXZ_13d470(const void *v)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf7 = 0; float vq = 0.0f;
    vf4 = rgv_ld((char *)(v)); /* lqc2       $vf4, 0x0($4) */
    vf4 = rgv_mul(vf4, RGV_XYZ, vf4, vf4); /* vmul.xyz   $vf4, $vf4, $vf4 */
    vf5 = rgv_rot(vf5, RGV_XY, vf4); /* vmr32.xy   $vf5, $vf4 */
    vf6 = rgv_rot(vf6, RGV_X, vf5); /* vmr32.x    $vf6, $vf5 */
    vf7 = rgv_add(vf7, RGV_X, vf4, vf6); /* vadd.x     $vf7, $vf4, $vf6 */
    vq = rgv_sqrt(vf7, RGV_FX); /* .word      0x4A0703BD = vsqrt Q, vf7x */
    /* vwaitq */
    /* cfc2.ni    $2, $vi22 */
    /* mtc1       $2, $f0 */
    /* nop */
    return vq; /* cfc2 $2, vi22 (Q); mtc1 $2, $f0 */
}
