/* rg-override: replaces game/src/main/vec/VecSetLength_13e000.c sha256 21b87dbf1bcb9a24391e008005f2d53a40a71932fe5680ea31070ceeee15baf0
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

extern void VecNormalize_13bd90(void *d, const void *s);

/* d = normalize(s) * len (w = 0 * len). */
void VecSetLength_13e000(void *d, const void *s, f32 len)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 g_t0 = 0;
    u8 t[16];                                               /* sp+0x30 */
    VecNormalize_13bd90(t, s);                              /* jal VecNormalize; $4 = sp+0x30, $5 = s */
    vf4 = rgv_ld(t);                                      /* lqc2 vf4, 0($3=sp+0x30) */
    g_t0 = rgv_wf(g_t0, len);                                    /* mfc1 $8, $f20 */
    vf5 = g_t0;                                     /* qmtc2 $8, vf5 */
    vf6 = rgv_mulbc(vf6, RGV_XYZW, vf4, vf5, RGV_FX);        /* vmulx.xyzw vf6, vf4, vf5x */
    rgv_st(d, vf6);                                      /* sqc2 vf6, 0($16) */
}
