/* rg-override: replaces game/src/main/vec/VecSetOnes_13e180.c sha256 ad6b89d1e37f249edc3f1f4359f00753d9ab44439d507bdfd3265cec7e101c5b
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void VecSetOnes_13e180(void *d)
{  rg_u128 vf1 = 0;
    vf1 = rgv_maxbc(vf1, RGV_XYZ, RGV_VF0, RGV_VF0, RGV_FW); /* vmaxw.xyz  $vf1, $vf0, $vf0w */
    vf1 = rgv_mulbc(vf1, RGV_W, RGV_VF0, RGV_VF0, RGV_FX); /* vmulx.w    $vf1, $vf0, $vf0x */
    rgv_st((char *)(d), vf1); /* sqc2      $vf1, 0x0($4) */
}
