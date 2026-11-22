/* rg-override: replaces game/src/main/vec/VecSetOnes4_13e170.c sha256 57cef282672938c03bd34af34f677b01cd94ef78beec7aedd03b675c6c740db5
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void VecSetOnes4_13e170(void *d)
{  rg_u128 vf1 = 0;
    vf1 = rgv_maxbc(vf1, RGV_XYZW, RGV_VF0, RGV_VF0, RGV_FW); /* vmaxw.xyzw $vf1, $vf0, $vf0w */
    rgv_st((char *)(d), vf1); /* sqc2      $vf1, 0x0($4) */
}
