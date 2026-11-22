/* rg-override: replaces game/src/main/matrix/MatZero_13d2c0.c sha256 1c3e305de17964d26908fe4a3b36e138b78e25528f7ab2ab9a73dc4df7303ffc
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void MatZero_13d2c0(void *m)
{  rg_u128 vf1 = 0;
    vf1 = rgv_sub(vf1, RGV_XYZW, vf1, vf1); /* vsub.xyzw  $vf1, $vf1, $vf1 */
    rgv_st((char *)(m) + 0x30, vf1); /* sqc2       $vf1, 0x30($4) */
    rgv_st((char *)(m) + 0x20, vf1); /* sqc2       $vf1, 0x20($4) */
    rgv_st((char *)(m) + 0x10, vf1); /* sqc2       $vf1, 0x10($4) */
    rgv_st((char *)(m), vf1); /* sqc2      $vf1, 0x0($4) */
}
