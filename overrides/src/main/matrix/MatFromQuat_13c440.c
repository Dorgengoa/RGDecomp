/* rg-override: replaces game/src/main/matrix/MatFromQuat_13c440.c sha256 cd47273d2071550e2e31b5c1ddea073a33d91bfd17620aee7330646ae87ebf9d
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"
extern u8 D_0047DE10[]; /* gp-0x7360: {sqrt(2), 0, 0, 0} */
void MatFromQuat_13c440(void *d, const void *q)
{  rg_u128 vf1 = 0; rg_u128 vf2 = 0; rg_u128 vf3 = 0; rg_u128 vf10 = 0; rg_u128 vf11 = 0; rg_u128 vf12 = 0; rg_u128 vf15 = 0; rg_u128 vf16 = 0; rg_u128 vf17 = 0; rg_u128 vacc = 0; char *gp_v1 = 0;
    gp_v1 = (char *)((char *)(D_0047DE10) + 0); /* addiu      $3, $28, -0x7360 */
    vf10 = rgv_ld((char *)(q)); /* lqc2       $vf10, 0x0($5) */
    vf2 = rgv_ld(gp_v1); /* lqc2       $vf2, 0x0($3) */
    vacc = rgv_mul(vacc, RGV_XYZ, vf10, vf10); /* vmula.xyz  $ACC, $vf10, $vf10 */
    vf11 = rgv_mulbc(vf11, RGV_XYZW, vf10, vf2, RGV_FX); /* vmulx.xyzw $vf11, $vf10, $vf2x */
    vf15 = rgv_rot(vf15, RGV_W, RGV_VF0); /* vmr32.w    $vf15, $vf0 */
    vf16 = rgv_rot(vf16, RGV_W, RGV_VF0); /* vmr32.w    $vf16, $vf0 */
    vf17 = rgv_rot(vf17, RGV_W, RGV_VF0); /* vmr32.w    $vf17, $vf0 */
    vf12 = rgv_madd(vf12, RGV_XYZ, vacc, vf10, vf10); /* vmadd.xyz  $vf12, $vf10, $vf10 */
    vf1 = rgv_addbc(vf1, RGV_XYZ, RGV_VF0, RGV_VF0, RGV_FW); /* vaddw.xyz  $vf1, $vf0, $vf0w */
    vacc = rgv_opmula(vacc, vf11, vf11); /* vopmula.xyz $ACC, $vf11, $vf11 */
    vf2 = rgv_msubbc(vf2, RGV_XYZ, vacc, vf11, vf11, RGV_FW); /* vmsubw.xyz $vf2, $vf11, $vf11w */
    vf3 = rgv_maddbc(vf3, RGV_XYZ, vacc, vf11, vf11, RGV_FW); /* vmaddw.xyz $vf3, $vf11, $vf11w */
    vacc = rgv_addbc(vacc, RGV_XYZ, RGV_VF0, RGV_VF0, RGV_FW); /* vaddaw.xyz $ACC, $vf0, $vf0w */
    vacc = rgv_msubbc(vacc, RGV_YZ, vacc, vf1, vf12, RGV_FX); /* vmsubax.yz $ACC, $vf1, $vf12x */
    vf17 = rgv_msubbc(vf17, RGV_Z, vacc, vf1, vf12, RGV_FY); /* vmsuby.z   $vf17, $vf1, $vf12y */
    vacc = rgv_msubbc(vacc, RGV_X, vacc, vf1, vf12, RGV_FY); /* vmsubay.x  $ACC, $vf1, $vf12y */
    vf16 = rgv_msubbc(vf16, RGV_Y, vacc, vf1, vf12, RGV_FZ); /* vmsubz.y   $vf16, $vf1, $vf12z */
    vf15 = rgv_rot(vf15, RGV_Y, vf2); /* vmr32.y    $vf15, $vf2 */
    vf15 = rgv_msubbc(vf15, RGV_X, vacc, vf1, vf12, RGV_FZ); /* vmsubz.x   $vf15, $vf1, $vf12z */
    vf17 = rgv_rot(vf17, RGV_X, vf2); /* vmr32.x    $vf17, $vf2 */
    vf15 = rgv_addbc(vf15, RGV_Z, RGV_VF0, vf3, RGV_FY); /* vaddy.z    $vf15, $vf0, $vf3y */
    vf11 = rgv_rot(vf11, RGV_W, vf2); /* vmr32.w    $vf11, $vf2 */
    vf16 = rgv_rot(vf16, RGV_Z, vf11); /* vmr32.z    $vf16, $vf11 */
    vf17 = rgv_addbc(vf17, RGV_Y, RGV_VF0, vf3, RGV_FX); /* vaddx.y    $vf17, $vf0, $vf3x */
    vf3 = rgv_rot(vf3, RGV_Y, vf3); /* vmr32.y    $vf3, $vf3 */
    vf16 = rgv_rot(vf16, RGV_X, vf3); /* vmr32.x    $vf16, $vf3 */
    rgv_st((char *)(d), vf15); /* sqc2       $vf15, 0x0($4) */
    rgv_st((char *)(d) + 0x10, vf16); /* sqc2       $vf16, 0x10($4) */
    rgv_st((char *)(d) + 0x20, vf17); /* sqc2      $vf17, 0x20($4) */
}
