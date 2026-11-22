/* rg-override: replaces game/src/main/camera/AabbLoadToVu_13bfc0.c sha256 f8ab267254c63a90e5b4934c13d2bc39f667510ff645e8b962da0a5beffaf530
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
/* RG_VU0_LOCAL: the cross-file register protocol with AabbPlaneDistances_13bf50 /
   AabbLoadToVu_13bfc0 (vf7, vf10-12) shares the named context `xfbox` (docs/NATIVE-CPU.md) */
#include "port/vmath_ctx.h" /* the xfbox protocol's shared values (was the named context xfbox) */
#include "types.h"
extern u8 D_0047DE20[]; /* gp-0x7350: {0.5, 0, 0, 0} */
void AabbLoadToVu_13bfc0(const void *box, const void *m)
{
    rgv_ctx_xfbox.gp_v1 = (char *)((char *)(D_0047DE20) + 0); /* addiu      $3, $28, -0x7350 */
    rgv_ctx_xfbox.vf3 = rgv_ld(rgv_ctx_xfbox.gp_v1); /* lqc2       $vf3, 0x0($3) */
    rgv_ctx_xfbox.vf1 = rgv_ld((char *)(box)); /* lqc2       $vf1, 0x0($4) */
    rgv_ctx_xfbox.vf2 = rgv_ld((char *)(box) + 0x10); /* lqc2       $vf2, 0x10($4) */
    rgv_ctx_xfbox.vacc = rgv_mulbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vf1, rgv_ctx_xfbox.vf3, RGV_FX); /* vmulax.xyzw $ACC, $vf1, $vf3x */
    rgv_ctx_xfbox.vf5 = rgv_msubbc(rgv_ctx_xfbox.vf5, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf2, rgv_ctx_xfbox.vf3, RGV_FX); /* vmsubx.xyzw $vf5, $vf2, $vf3x */
    rgv_ctx_xfbox.vf6 = rgv_add(rgv_ctx_xfbox.vf6, RGV_XYZW, rgv_ctx_xfbox.vf5, rgv_ctx_xfbox.vf2); /* vadd.xyzw  $vf6, $vf5, $vf2 */
    rgv_ctx_xfbox.vf10 = rgv_ld((char *)(m)); /* lqc2       $vf10, 0x0($5) */
    rgv_ctx_xfbox.vf11 = rgv_ld((char *)(m) + 0x10); /* lqc2       $vf11, 0x10($5) */
    rgv_ctx_xfbox.vf12 = rgv_ld((char *)(m) + 0x20); /* lqc2       $vf12, 0x20($5) */
    rgv_ctx_xfbox.vf13 = rgv_ld((char *)(m) + 0x30); /* lqc2       $vf13, 0x30($5) */
    rgv_ctx_xfbox.vacc = rgv_mulbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vf10, rgv_ctx_xfbox.vf6, RGV_FX); /* vmulax.xyzw $ACC, $vf10, $vf6x */
    rgv_ctx_xfbox.vacc = rgv_maddbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf11, rgv_ctx_xfbox.vf6, RGV_FY); /* vmadday.xyzw $ACC, $vf11, $vf6y */
    rgv_ctx_xfbox.vacc = rgv_maddbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf12, rgv_ctx_xfbox.vf6, RGV_FZ); /* vmaddaz.xyzw $ACC, $vf12, $vf6z */
    rgv_ctx_xfbox.vf7 = rgv_maddbc(rgv_ctx_xfbox.vf7, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf13, RGV_VF0, RGV_FW); /* vmaddw.xyzw $vf7, $vf13, $vf0w */
    rgv_ctx_xfbox.vf10 = rgv_mulbc(rgv_ctx_xfbox.vf10, RGV_XYZW, rgv_ctx_xfbox.vf10, rgv_ctx_xfbox.vf5, RGV_FX); /* vmulx.xyzw $vf10, $vf10, $vf5x */
    rgv_ctx_xfbox.vf11 = rgv_mulbc(rgv_ctx_xfbox.vf11, RGV_XYZW, rgv_ctx_xfbox.vf11, rgv_ctx_xfbox.vf5, RGV_FY); /* vmuly.xyzw $vf11, $vf11, $vf5y */
    rgv_ctx_xfbox.vf12 = rgv_mulbc(rgv_ctx_xfbox.vf12, RGV_XYZW, rgv_ctx_xfbox.vf12, rgv_ctx_xfbox.vf5, RGV_FZ); /* vmulz.xyzw $vf12, $vf12, $vf5z */
}
