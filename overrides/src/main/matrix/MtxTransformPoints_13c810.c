/* rg-override: replaces game/src/main/matrix/MtxTransformPoints_13c810.c sha256 03b025f4134f896cde6a4f12da4719119e70d6d72e597c82ea55dd2f25ef0203
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

/* d[i] = m * s[i] (full 4x4, w included) for n points.  The loop counter is
   tested after the decrement (bgez), so n <= 0 still transforms one point, and
   the software-pipelined lqc2 reads one qword past the last source point. */
void MtxTransformPoints_13c810(void *d, const void *m, const void *s, s32 n)
{  rg_u128 vf10 = 0; rg_u128 vf11 = 0; rg_u128 vf12 = 0; rg_u128 vf13 = 0; rg_u128 vf16 = 0; rg_u128 vf17 = 0; rg_u128 vacc = 0;
    s32 k = n - 1;                                                  /* addi $3, $7, -1 */
    char *dp = (char *)d;
    const char *sp = (const char *)s;
    vf16 = rgv_ld(sp);                                            /* lqc2 vf16, 0($6) */
    vf10 = rgv_ld((const char *)m);                               /* lqc2 vf10, 0($5) */
    vf11 = rgv_ld((const char *)m + 0x10);                        /* lqc2 vf11, 0x10($5) */
    vf12 = rgv_ld((const char *)m + 0x20);                        /* lqc2 vf12, 0x20($5) */
    vf13 = rgv_ld((const char *)m + 0x30);                        /* lqc2 vf13, 0x30($5) */
    do {
        vacc = rgv_mulbc(vacc, RGV_XYZW, vf10, vf16, RGV_FX);         /* vmulax.xyzw ACC, vf10, vf16x */
        vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf11, vf16, RGV_FY);        /* vmadday.xyzw ACC, vf11, vf16y */
        vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf12, vf16, RGV_FZ);        /* vmaddaz.xyzw ACC, vf12, vf16z */
        vf17 = rgv_maddbc(vf17, RGV_XYZW, vacc, vf13, vf16, RGV_FW);        /* vmaddw.xyzw vf17, vf13, vf16w */
        k = k - 1;                                                  /* addi $3, $3, -1 */
        dp += 0x10;                                                 /* addi $4, $4, 0x10 */
        sp += 0x10;                                                 /* addi $6, $6, 0x10 */
        rgv_st(dp - 0x10, vf17);                                 /* sqc2 vf17, -0x10($4) */
        vf16 = rgv_ld(sp);                                        /* lqc2 vf16, 0($6) */
    } while (k >= 0);                                               /* bgez $3, loop; vnop */
}
