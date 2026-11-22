/* rg-override: replaces game/src/main/vec/AabbCorners_13e190.c sha256 48f69987601abe5c3ca8a680640e7641a778a23b919a557f44a3074628199372
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void AabbCorners_13e190(void *d, const void *lo, const void *hi)
{  rg_u128 vf1 = 0; rg_u128 vf2 = 0; rg_u128 vf3 = 0; rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf7 = 0; rg_u128 vf8 = 0;
    vf1 = rgv_ld((char *)(lo)); /* lqc2       $vf1, 0x0($5) */
    vf2 = rgv_ld((char *)(hi)); /* lqc2       $vf2, 0x0($6) */
    vf3 = rgv_addbc(vf3, RGV_XYZW, vf2, RGV_VF0, RGV_FX); /* vaddx.xyzw $vf3, $vf2, $vf0x */
    vf4 = rgv_addbc(vf4, RGV_XYZW, vf2, RGV_VF0, RGV_FX); /* vaddx.xyzw $vf4, $vf2, $vf0x */
    vf5 = rgv_addbc(vf5, RGV_XYZW, vf2, RGV_VF0, RGV_FX); /* vaddx.xyzw $vf5, $vf2, $vf0x */
    vf6 = rgv_addbc(vf6, RGV_XYZW, vf1, RGV_VF0, RGV_FX); /* vaddx.xyzw $vf6, $vf1, $vf0x */
    vf7 = rgv_addbc(vf7, RGV_XYZW, vf1, RGV_VF0, RGV_FX); /* vaddx.xyzw $vf7, $vf1, $vf0x */
    vf8 = rgv_addbc(vf8, RGV_XYZW, vf1, RGV_VF0, RGV_FX); /* vaddx.xyzw $vf8, $vf1, $vf0x */
    rgv_st((char *)(d), vf2); /* sqc2       $vf2, 0x0($4) */
    rgv_st((char *)(d) + 0x70, vf1); /* sqc2       $vf1, 0x70($4) */
    vf3 = rgv_addbc(vf3, RGV_X, vf1, RGV_VF0, RGV_FX); /* vaddx.x    $vf3, $vf1, $vf0x */
    vf4 = rgv_addbc(vf4, RGV_Y, vf1, RGV_VF0, RGV_FX); /* vaddx.y    $vf4, $vf1, $vf0x */
    vf5 = rgv_addbc(vf5, RGV_Z, vf1, RGV_VF0, RGV_FX); /* vaddx.z    $vf5, $vf1, $vf0x */
    vf6 = rgv_addbc(vf6, RGV_X, vf2, RGV_VF0, RGV_FX); /* vaddx.x    $vf6, $vf2, $vf0x */
    vf7 = rgv_addbc(vf7, RGV_Y, vf2, RGV_VF0, RGV_FX); /* vaddx.y    $vf7, $vf2, $vf0x */
    vf8 = rgv_addbc(vf8, RGV_Z, vf2, RGV_VF0, RGV_FX); /* vaddx.z    $vf8, $vf2, $vf0x */
    rgv_st((char *)(d) + 0x10, vf3); /* sqc2       $vf3, 0x10($4) */
    rgv_st((char *)(d) + 0x20, vf4); /* sqc2       $vf4, 0x20($4) */
    rgv_st((char *)(d) + 0x40, vf5); /* sqc2       $vf5, 0x40($4) */
    rgv_st((char *)(d) + 0x60, vf6); /* sqc2       $vf6, 0x60($4) */
    rgv_st((char *)(d) + 0x50, vf7); /* sqc2       $vf7, 0x50($4) */
    rgv_st((char *)(d) + 0x30, vf8); /* sqc2      $vf8, 0x30($4) */
}
