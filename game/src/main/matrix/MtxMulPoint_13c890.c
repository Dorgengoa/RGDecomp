/* rgp:protos */
#define RGP_SELF_MtxMulPoint_13c890 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "vec.h"

/* Matrix times vector, VU0 macro mode: one `vmulax` and three `vmadd`s down
   the accumulator. The VECTOR is loaded FIRST here and the matrix rows after
   it -- MtxMulVec4_10a8c0 does the same arithmetic with the loads the other way
   round and different registers, which is what says they are two hand-written
   routines rather than one inlined twice. */

void MtxMulPoint_13c890(Vec4 *pd, const Mtx4 *pm, const Vec4 *pv)
{  rg_u128 vf10 = 0; rg_u128 vf11 = 0; rg_u128 vf12 = 0; rg_u128 vf13 = 0; rg_u128 vf16 = 0; rg_u128 vf17 = 0; rg_u128 vacc = 0;
    { /* [port] vu0asm: asm block -> VU0 model */
vf16 = rgv_ld((char *)(pv)); /* lqc2         vf16, 0(pv) */
vf10 = rgv_ld((char *)(pm)); /* lqc2         vf10, 0(pm) */
vf11 = rgv_ld((char *)(pm) + 0x10); /* lqc2         vf11, 0x10(pm) */
vf12 = rgv_ld((char *)(pm) + 0x20); /* lqc2         vf12, 0x20(pm) */
vf13 = rgv_ld((char *)(pm) + 0x30); /* lqc2         vf13, 0x30(pm) */
vacc = rgv_mulbc(vacc, RGV_XYZW, vf10, vf16, RGV_FX); /* vmulax.xyzw  ACC, vf10, vf16x */
vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf11, vf16, RGV_FY); /* vmadday.xyzw ACC, vf11, vf16y */
vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf12, vf16, RGV_FZ); /* vmaddaz.xyzw ACC, vf12, vf16z */
vf17 = rgv_maddbc(vf17, RGV_XYZW, vacc, vf13, RGV_VF0, RGV_FW); /* vmaddw.xyzw  vf17, vf13, vf0w */
rgv_st((char *)(pd), vf17); /* sqc2         vf17, 0(pd) */
}
}
