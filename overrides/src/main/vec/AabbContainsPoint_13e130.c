/* rg-override: replaces game/src/main/vec/AabbContainsPoint_13e130.c sha256 98b6bd110fe8a769bc04e24b416c8d3b4e0714d1f854b0059e21a795fa537a21
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

/* The VU0 model does not keep MAC/status flags (cfc2 vi16 reads 0), so the
   sticky sign flag (status bit 7, SS) these vsubs raise is computed here from
   the sign bits of the masked .xyz result lanes. */
static int rg_sign_xyz__r25(rg_u128 *rgp_vf25)
{

    return (int)((rgv_in(*rgp_vf25).u[0] | rgv_in(*rgp_vf25).u[1] | rgv_in(*rgp_vf25).u[2]) >> 31);

}

/* 1 when every xyz lane of (a - p) and (p - b) is non-negative. */
s32 AabbContainsPoint_13e130(const void *p, const void *a, const void *b)
{  rg_u128 vf1 = 0; rg_u128 vf10 = 0; rg_u128 vf11 = 0; rg_u128 vf25 = 0;
    int ss;
    vf1 = rgv_ld(p);                                   /* lqc2 vf1, 0($4) */
    vf10 = rgv_ld(a);                                  /* lqc2 vf10, 0($5) */
    vf11 = rgv_ld(b);                                  /* lqc2 vf11, 0($6) */
    ss = 0;                                              /* ctc2 $0, vi16 */
    vf25 = rgv_sub(vf25, RGV_XYZ, vf10, vf1); /* vsub.xyz vf25, vf10, vf1 */
    ss |= rg_sign_xyz__r25(&vf25);
    vf25 = rgv_sub(vf25, RGV_XYZ, vf1, vf11); /* vsub.xyz vf25, vf1, vf11 */
    ss |= rg_sign_xyz__r25(&vf25);
    /* cfc2 $2, vi16; andi $2, $2, 0x80; xor $2, $2, $0; sltiu $2, $2, 1 */
    return ss == 0;
}
