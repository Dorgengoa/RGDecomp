/* rg-override: replaces game/src/main/vec/VecSubInPlace_13e050.c sha256 540cb98c26fd3cd12eda27218a5dcab9502e342c2ac64a9f89e17151ebec91d4
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void VecSubInPlace_13e050(void *d, const void *b)
{  rg_u128 vf15 = 0; rg_u128 vf16 = 0;
    vf15 = rgv_ld((char *)(d)); /* lqc2      vf15, 0x0($4) */
    vf16 = rgv_ld((char *)(b)); /* lqc2      vf16, 0x0($5) */
    vf15 = rgv_sub(vf15, RGV_XYZW, vf15, vf16); /* vsub.xyzw vf15, vf15, vf16 */
    rgv_st((char *)(d), vf15); /* sqc2      vf15, 0x0($4) */
}
