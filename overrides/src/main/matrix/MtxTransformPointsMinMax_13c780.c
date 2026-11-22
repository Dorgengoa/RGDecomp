/* rg-override: replaces game/src/main/matrix/MtxTransformPointsMinMax_13c780.c sha256 8c786a61aad9855beaa5a1d9c88da561b31b20d1815b9e93fc085a871f7983e1
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

/* d[i] = m * s[i] for n points (n >= 2 as the loop is laid out: the first
   point is peeled and the loop runs at least once), writing the running
   per-lane max to *mx and min to *mn.  The pipelined lqc2 reads one qword
   past the last source point. */
void MtxTransformPointsMinMax_13c780(void *d, const void *m, const void *s, s32 n,
                                     void *mx, void *mn)
{  rg_u128 vf10 = 0; rg_u128 vf11 = 0; rg_u128 vf12 = 0; rg_u128 vf13 = 0; rg_u128 vf16 = 0; rg_u128 vf17 = 0; rg_u128 vf20 = 0; rg_u128 vf21 = 0; rg_u128 vacc = 0;
    s32 k = n - 1;                                                  /* addi $3, $7, -1 */
    char *dp;
    const char *sp;
    vf16 = rgv_ld(s);                                             /* lqc2 vf16, 0($6) */
    vf10 = rgv_ld((const char *)m);                               /* lqc2 vf10, 0($5) */
    vf11 = rgv_ld((const char *)m + 0x10);                        /* lqc2 vf11, 0x10($5) */
    vf12 = rgv_ld((const char *)m + 0x20);                        /* lqc2 vf12, 0x20($5) */
    vf13 = rgv_ld((const char *)m + 0x30);                        /* lqc2 vf13, 0x30($5) */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf10, vf16, RGV_FX);             /* vmulax.xyzw ACC, vf10, vf16x */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf11, vf16, RGV_FY);            /* vmadday.xyzw ACC, vf11, vf16y */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf12, vf16, RGV_FZ);            /* vmaddaz.xyzw ACC, vf12, vf16z */
    vf17 = rgv_maddbc(vf17, RGV_XYZW, vacc, vf13, vf16, RGV_FW);            /* vmaddw.xyzw vf17, vf13, vf16w */
    k = k - 1;                                                      /* addi $3, $3, -1 */
    dp = (char *)d + 0x10;                                          /* addi $5, $4, 0x10 */
    sp = (const char *)s + 0x10;                                    /* addi $4, $6, 0x10 */
    rgv_st(dp - 0x10, vf17);                                     /* sqc2 vf17, -0x10($5) */
    vf16 = rgv_ld(sp);                                            /* lqc2 vf16, 0($4) */
    vf20 = rgv_addbc(vf20, RGV_XYZW, vf17, RGV_VF0, RGV_FX);              /* vaddx.xyzw vf20, vf17, vf0x */
    vf21 = rgv_addbc(vf21, RGV_XYZW, vf17, RGV_VF0, RGV_FX);              /* vaddx.xyzw vf21, vf17, vf0x */
    do {
        vacc = rgv_mulbc(vacc, RGV_XYZW, vf10, vf16, RGV_FX);         /* vmulax.xyzw ACC, vf10, vf16x */
        vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf11, vf16, RGV_FY);        /* vmadday.xyzw ACC, vf11, vf16y */
        vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf12, vf16, RGV_FZ);        /* vmaddaz.xyzw ACC, vf12, vf16z */
        vf17 = rgv_maddbc(vf17, RGV_XYZW, vacc, vf13, vf16, RGV_FW);        /* vmaddw.xyzw vf17, vf13, vf16w */
        k = k - 1;                                                  /* addi $3, $3, -1 */
        dp += 0x10;                                                 /* addi $5, $5, 0x10 */
        sp += 0x10;                                                 /* addi $4, $4, 0x10 */
        rgv_st(dp - 0x10, vf17);                                 /* sqc2 vf17, -0x10($5) */
        vf16 = rgv_ld(sp);                                        /* lqc2 vf16, 0($4) */
        vf20 = rgv_max(vf20, RGV_XYZW, vf20, vf17);      /* vmax.xyzw vf20, vf20, vf17 */
        vf21 = rgv_min(vf21, RGV_XYZW, vf21, vf17);     /* (bgez delay) vmini.xyzw vf21, vf21, vf17 */
    } while (k >= 0);                                               /* bgez $3, loop */
    rgv_st(mx, vf20);                                            /* sqc2 vf20, 0($8) */
    rgv_st(mn, vf21);                                            /* sqc2 vf21, 0($9) */
}
