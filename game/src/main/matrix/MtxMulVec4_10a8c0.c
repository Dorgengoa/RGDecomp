/* rgp:protos */
#define RGP_SELF_MtxMulVec4_10a8c0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "vec.h"

/* Matrix times vector -- the other one. Same accumulator chain as
   MtxMulPoint_13c890 but the matrix rows load first, the vector last, the registers
   are vf4..vf9 instead of vf10..vf17, and the final `vmaddw` takes its w from
   the VECTOR rather than from vf0. That last difference is real arithmetic:
   this one uses v.w, MtxMulPoint_13c890 forces w to 1. */

void MtxMulVec4_10a8c0(Vec4 *pd, const Mtx4 *pm, const Vec4 *pv)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf7 = 0; rg_u128 vf8 = 0; rg_u128 vf9 = 0; rg_u128 vacc = 0;
    { /* [port] vu0asm: asm block -> VU0 model */
vf4 = rgv_ld((char *)(pm)); /* lqc2         vf4, 0(pm) */
vf5 = rgv_ld((char *)(pm) + 0x10); /* lqc2         vf5, 0x10(pm) */
vf6 = rgv_ld((char *)(pm) + 0x20); /* lqc2         vf6, 0x20(pm) */
vf7 = rgv_ld((char *)(pm) + 0x30); /* lqc2         vf7, 0x30(pm) */
vf8 = rgv_ld((char *)(pv)); /* lqc2         vf8, 0(pv) */
vacc = rgv_mulbc(vacc, RGV_XYZW, vf4, vf8, RGV_FX); /* vmulax.xyzw  ACC, vf4, vf8x */
vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf5, vf8, RGV_FY); /* vmadday.xyzw ACC, vf5, vf8y */
vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf6, vf8, RGV_FZ); /* vmaddaz.xyzw ACC, vf6, vf8z */
vf9 = rgv_maddbc(vf9, RGV_XYZW, vacc, vf7, vf8, RGV_FW); /* vmaddw.xyzw  vf9, vf7, vf8w */
rgv_st((char *)(pd), vf9); /* sqc2         vf9, 0(pd) */
}
}
