/* rg-override: replaces game/src/main/camera/AabbPlaneDistances_13bf50.c sha256 7097262c40918e346d327f679668320f603f1553ea4e7afccf65764114cc3114
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
/* RG_VU0_LOCAL: the cross-file register protocol with AabbPlaneDistances_13bf50 /
   AabbLoadToVu_13bfc0 (vf7, vf10-12) shares the named context `xfbox` (docs/NATIVE-CPU.md) */
#include "port/vmath_ctx.h" /* the xfbox protocol's shared values (was the named context xfbox) */
#include "types.h"

void AabbPlaneDistances_13bf50(void *ext, void *dist, const void *planes)
{
    rgv_ctx_xfbox.vf1 = rgv_ld((char *)(planes)); /* lqc2       $vf1, 0x0($6) */
    rgv_ctx_xfbox.vf2 = rgv_ld((char *)(planes) + 0x10); /* lqc2       $vf2, 0x10($6) */
    rgv_ctx_xfbox.vf3 = rgv_ld((char *)(planes) + 0x20); /* lqc2       $vf3, 0x20($6) */
    rgv_ctx_xfbox.vf4 = rgv_ld((char *)(planes) + 0x30); /* lqc2       $vf4, 0x30($6) */
    rgv_ctx_xfbox.vacc = rgv_mulbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vf1, rgv_ctx_xfbox.vf10, RGV_FX); /* vmulax.xyzw $ACC, $vf1, $vf10x */
    rgv_ctx_xfbox.vacc = rgv_maddbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf2, rgv_ctx_xfbox.vf10, RGV_FY); /* vmadday.xyzw $ACC, $vf2, $vf10y */
    rgv_ctx_xfbox.vf20 = rgv_maddbc(rgv_ctx_xfbox.vf20, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf3, rgv_ctx_xfbox.vf10, RGV_FZ); /* vmaddz.xyzw $vf20, $vf3, $vf10z */
    rgv_ctx_xfbox.vacc = rgv_mulbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vf1, rgv_ctx_xfbox.vf11, RGV_FX); /* vmulax.xyzw $ACC, $vf1, $vf11x */
    rgv_ctx_xfbox.vacc = rgv_maddbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf2, rgv_ctx_xfbox.vf11, RGV_FY); /* vmadday.xyzw $ACC, $vf2, $vf11y */
    rgv_ctx_xfbox.vf21 = rgv_maddbc(rgv_ctx_xfbox.vf21, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf3, rgv_ctx_xfbox.vf11, RGV_FZ); /* vmaddz.xyzw $vf21, $vf3, $vf11z */
    rgv_ctx_xfbox.vacc = rgv_mulbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vf1, rgv_ctx_xfbox.vf12, RGV_FX); /* vmulax.xyzw $ACC, $vf1, $vf12x */
    rgv_ctx_xfbox.vacc = rgv_maddbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf2, rgv_ctx_xfbox.vf12, RGV_FY); /* vmadday.xyzw $ACC, $vf2, $vf12y */
    rgv_ctx_xfbox.vf22 = rgv_maddbc(rgv_ctx_xfbox.vf22, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf3, rgv_ctx_xfbox.vf12, RGV_FZ); /* vmaddz.xyzw $vf22, $vf3, $vf12z */
    rgv_ctx_xfbox.vf20 = rgv_abs(rgv_ctx_xfbox.vf20, RGV_XYZW, rgv_ctx_xfbox.vf20); /* vabs.xyzw  $vf20, $vf20 */
    rgv_ctx_xfbox.vf21 = rgv_abs(rgv_ctx_xfbox.vf21, RGV_XYZW, rgv_ctx_xfbox.vf21); /* vabs.xyzw  $vf21, $vf21 */
    rgv_ctx_xfbox.vf22 = rgv_abs(rgv_ctx_xfbox.vf22, RGV_XYZW, rgv_ctx_xfbox.vf22); /* vabs.xyzw  $vf22, $vf22 */
    rgv_ctx_xfbox.vacc = rgv_add(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vf20, rgv_ctx_xfbox.vf21); /* vadda.xyzw $ACC, $vf20, $vf21 */
    rgv_ctx_xfbox.vf25 = rgv_maddbc(rgv_ctx_xfbox.vf25, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf22, RGV_VF0, RGV_FW); /* vmaddw.xyzw $vf25, $vf22, $vf0w */
    rgv_ctx_xfbox.vacc = rgv_mulbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vf1, rgv_ctx_xfbox.vf7, RGV_FX); /* vmulax.xyzw $ACC, $vf1, $vf7x */
    rgv_ctx_xfbox.vacc = rgv_maddbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf2, rgv_ctx_xfbox.vf7, RGV_FY); /* vmadday.xyzw $ACC, $vf2, $vf7y */
    rgv_ctx_xfbox.vacc = rgv_maddbc(rgv_ctx_xfbox.vacc, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf3, rgv_ctx_xfbox.vf7, RGV_FZ); /* vmaddaz.xyzw $ACC, $vf3, $vf7z */
    rgv_ctx_xfbox.vf26 = rgv_maddbc(rgv_ctx_xfbox.vf26, RGV_XYZW, rgv_ctx_xfbox.vacc, rgv_ctx_xfbox.vf4, RGV_VF0, RGV_FW); /* vmaddw.xyzw $vf26, $vf4, $vf0w */
    rgv_st((char *)(dist), rgv_ctx_xfbox.vf26); /* sqc2       $vf26, 0x0($5) */
    rgv_st((char *)(ext), rgv_ctx_xfbox.vf25); /* sqc2      $vf25, 0x0($4) */
}
