/* rg-override: replaces game/src/main/vec/VecAddScaled_13bdd0.c sha256 0a68fffec0c054681389760a6aabb26071e2b6c85b22ba3b3e04a5c357ac458a
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void VecAddScaled_13bdd0(void *d, const void *s, f32 t)
{  rg_u128 vf3 = 0; rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vacc = 0; rg_u128 g_t0 = 0;
    vf3 = rgv_ld((char *)(d)); /* lqc2       $vf3, 0x0($4) */
    vf4 = rgv_ld((char *)(s)); /* lqc2       $vf4, 0x0($5) */
    g_t0 = rgv_wf(g_t0, (t)); /* mfc1       $8, $f12 */
    /* nop */
    vf5 = g_t0; /* qmtc2.ni   $8, $vf5 */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf3, RGV_VF0, RGV_FW); /* vmulaw.xyzw $ACC, $vf3, $vf0w */
    vf6 = rgv_maddbc(vf6, RGV_XYZW, vacc, vf4, vf5, RGV_FX); /* vmaddx.xyzw $vf6, $vf4, $vf5x */
    rgv_st((char *)(d), vf6); /* sqc2      $vf6, 0x0($4) */
}
