/* rg-override: replaces game/src/main/matrix/MtxIdentity_13d2e0.c sha256 3b1bc34ec890aad9ceb4b94397524c519305bb8e33af1415be0f35a3a82df435
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void MtxIdentity_13d2e0(void *m)
{  rg_u128 vf1 = 0; rg_u128 vf2 = 0; rg_u128 vf3 = 0;
    vf1 = rgv_rot(vf1, RGV_XYZW, RGV_VF0); /* vmr32.xyzw $vf1, $vf0 */
    vf2 = rgv_rot(vf2, RGV_XYZW, vf1); /* vmr32.xyzw $vf2, $vf1 */
    vf3 = rgv_rot(vf3, RGV_XYZW, vf2); /* vmr32.xyzw $vf3, $vf2 */
    rgv_st((char *)(m) + 0x30, RGV_VF0); /* sqc2       $vf0, 0x30($4) */
    rgv_st((char *)(m) + 0x20, vf1); /* sqc2       $vf1, 0x20($4) */
    rgv_st((char *)(m) + 0x10, vf2); /* sqc2       $vf2, 0x10($4) */
    rgv_st((char *)(m), vf3); /* sqc2      $vf3, 0x0($4) */
}
