/* rg-override: replaces game/src/main/matrix/MtxMulChain4_13cff0.c sha256 ad46d07b817458d772832d9b07d9aaa9a6d6ee47e4a5cb7eb7cf338d550516a6
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

void MtxMulChain4_13cff0(void *d, const void *a, const void *b, const void *c, const void *e)
{  rg_u128 vf1 = 0; rg_u128 vf2 = 0; rg_u128 vf3 = 0; rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf7 = 0; rg_u128 vf8 = 0; rg_u128 vf9 = 0; rg_u128 vf10 = 0; rg_u128 vf11 = 0; rg_u128 vf12 = 0; rg_u128 vf13 = 0; rg_u128 vf14 = 0; rg_u128 vf15 = 0; rg_u128 vf16 = 0; rg_u128 vf20 = 0; rg_u128 vf21 = 0; rg_u128 vf22 = 0; rg_u128 vf23 = 0; rg_u128 vf24 = 0; rg_u128 vf25 = 0; rg_u128 vf26 = 0; rg_u128 vf27 = 0; rg_u128 vacc = 0;
    vf1 = rgv_ld((char *)(a)); /* lqc2       $vf1, 0x0($5) */
    vf2 = rgv_ld((char *)(a) + 0x10); /* lqc2       $vf2, 0x10($5) */
    vf3 = rgv_ld((char *)(a) + 0x20); /* lqc2       $vf3, 0x20($5) */
    vf4 = rgv_ld((char *)(a) + 0x30); /* lqc2       $vf4, 0x30($5) */
    vf5 = rgv_ld((char *)(b)); /* lqc2       $vf5, 0x0($6) */
    vf6 = rgv_ld((char *)(b) + 0x10); /* lqc2       $vf6, 0x10($6) */
    vf7 = rgv_ld((char *)(b) + 0x20); /* lqc2       $vf7, 0x20($6) */
    vf8 = rgv_ld((char *)(b) + 0x30); /* lqc2       $vf8, 0x30($6) */
    vf9 = rgv_ld((char *)(c)); /* lqc2       $vf9, 0x0($7) */
    vf10 = rgv_ld((char *)(c) + 0x10); /* lqc2       $vf10, 0x10($7) */
    vf11 = rgv_ld((char *)(c) + 0x20); /* lqc2       $vf11, 0x20($7) */
    vf12 = rgv_ld((char *)(c) + 0x30); /* lqc2       $vf12, 0x30($7) */
    vf13 = rgv_ld((char *)(e)); /* lqc2       $vf13, 0x0($8) */
    vf14 = rgv_ld((char *)(e) + 0x10); /* lqc2       $vf14, 0x10($8) */
    vf15 = rgv_ld((char *)(e) + 0x20); /* lqc2       $vf15, 0x20($8) */
    vf16 = rgv_ld((char *)(e) + 0x30); /* lqc2       $vf16, 0x30($8) */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf1, vf5, RGV_FX); /* vmulax.xyzw $ACC, $vf1, $vf5x */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf2, vf5, RGV_FY); /* vmadday.xyzw $ACC, $vf2, $vf5y */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf3, vf5, RGV_FZ); /* vmaddaz.xyzw $ACC, $vf3, $vf5z */
    vf20 = rgv_maddbc(vf20, RGV_XYZW, vacc, vf4, vf5, RGV_FW); /* vmaddw.xyzw $vf20, $vf4, $vf5w */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf1, vf6, RGV_FX); /* vmulax.xyzw $ACC, $vf1, $vf6x */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf2, vf6, RGV_FY); /* vmadday.xyzw $ACC, $vf2, $vf6y */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf3, vf6, RGV_FZ); /* vmaddaz.xyzw $ACC, $vf3, $vf6z */
    vf21 = rgv_maddbc(vf21, RGV_XYZW, vacc, vf4, vf6, RGV_FW); /* vmaddw.xyzw $vf21, $vf4, $vf6w */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf1, vf7, RGV_FX); /* vmulax.xyzw $ACC, $vf1, $vf7x */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf2, vf7, RGV_FY); /* vmadday.xyzw $ACC, $vf2, $vf7y */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf3, vf7, RGV_FZ); /* vmaddaz.xyzw $ACC, $vf3, $vf7z */
    vf22 = rgv_maddbc(vf22, RGV_XYZW, vacc, vf4, vf7, RGV_FW); /* vmaddw.xyzw $vf22, $vf4, $vf7w */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf1, vf8, RGV_FX); /* vmulax.xyzw $ACC, $vf1, $vf8x */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf2, vf8, RGV_FY); /* vmadday.xyzw $ACC, $vf2, $vf8y */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf3, vf8, RGV_FZ); /* vmaddaz.xyzw $ACC, $vf3, $vf8z */
    vf23 = rgv_maddbc(vf23, RGV_XYZW, vacc, vf4, vf8, RGV_FW); /* vmaddw.xyzw $vf23, $vf4, $vf8w */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf20, vf9, RGV_FX); /* vmulax.xyzw $ACC, $vf20, $vf9x */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf21, vf9, RGV_FY); /* vmadday.xyzw $ACC, $vf21, $vf9y */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf22, vf9, RGV_FZ); /* vmaddaz.xyzw $ACC, $vf22, $vf9z */
    vf24 = rgv_maddbc(vf24, RGV_XYZW, vacc, vf23, vf9, RGV_FW); /* vmaddw.xyzw $vf24, $vf23, $vf9w */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf20, vf10, RGV_FX); /* vmulax.xyzw $ACC, $vf20, $vf10x */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf21, vf10, RGV_FY); /* vmadday.xyzw $ACC, $vf21, $vf10y */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf22, vf10, RGV_FZ); /* vmaddaz.xyzw $ACC, $vf22, $vf10z */
    vf25 = rgv_maddbc(vf25, RGV_XYZW, vacc, vf23, vf10, RGV_FW); /* vmaddw.xyzw $vf25, $vf23, $vf10w */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf20, vf11, RGV_FX); /* vmulax.xyzw $ACC, $vf20, $vf11x */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf21, vf11, RGV_FY); /* vmadday.xyzw $ACC, $vf21, $vf11y */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf22, vf11, RGV_FZ); /* vmaddaz.xyzw $ACC, $vf22, $vf11z */
    vf26 = rgv_maddbc(vf26, RGV_XYZW, vacc, vf23, vf11, RGV_FW); /* vmaddw.xyzw $vf26, $vf23, $vf11w */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf20, vf12, RGV_FX); /* vmulax.xyzw $ACC, $vf20, $vf12x */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf21, vf12, RGV_FY); /* vmadday.xyzw $ACC, $vf21, $vf12y */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf22, vf12, RGV_FZ); /* vmaddaz.xyzw $ACC, $vf22, $vf12z */
    vf27 = rgv_maddbc(vf27, RGV_XYZW, vacc, vf23, vf12, RGV_FW); /* vmaddw.xyzw $vf27, $vf23, $vf12w */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf24, vf13, RGV_FX); /* vmulax.xyzw $ACC, $vf24, $vf13x */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf25, vf13, RGV_FY); /* vmadday.xyzw $ACC, $vf25, $vf13y */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf26, vf13, RGV_FZ); /* vmaddaz.xyzw $ACC, $vf26, $vf13z */
    vf20 = rgv_maddbc(vf20, RGV_XYZW, vacc, vf27, vf13, RGV_FW); /* vmaddw.xyzw $vf20, $vf27, $vf13w */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf24, vf14, RGV_FX); /* vmulax.xyzw $ACC, $vf24, $vf14x */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf25, vf14, RGV_FY); /* vmadday.xyzw $ACC, $vf25, $vf14y */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf26, vf14, RGV_FZ); /* vmaddaz.xyzw $ACC, $vf26, $vf14z */
    vf21 = rgv_maddbc(vf21, RGV_XYZW, vacc, vf27, vf14, RGV_FW); /* vmaddw.xyzw $vf21, $vf27, $vf14w */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf24, vf15, RGV_FX); /* vmulax.xyzw $ACC, $vf24, $vf15x */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf25, vf15, RGV_FY); /* vmadday.xyzw $ACC, $vf25, $vf15y */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf26, vf15, RGV_FZ); /* vmaddaz.xyzw $ACC, $vf26, $vf15z */
    vf22 = rgv_maddbc(vf22, RGV_XYZW, vacc, vf27, vf15, RGV_FW); /* vmaddw.xyzw $vf22, $vf27, $vf15w */
    vacc = rgv_mulbc(vacc, RGV_XYZW, vf24, vf16, RGV_FX); /* vmulax.xyzw $ACC, $vf24, $vf16x */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf25, vf16, RGV_FY); /* vmadday.xyzw $ACC, $vf25, $vf16y */
    vacc = rgv_maddbc(vacc, RGV_XYZW, vacc, vf26, vf16, RGV_FZ); /* vmaddaz.xyzw $ACC, $vf26, $vf16z */
    vf23 = rgv_maddbc(vf23, RGV_XYZW, vacc, vf27, vf16, RGV_FW); /* vmaddw.xyzw $vf23, $vf27, $vf16w */
    rgv_st((char *)(d), vf20); /* sqc2       $vf20, 0x0($4) */
    rgv_st((char *)(d) + 0x10, vf21); /* sqc2       $vf21, 0x10($4) */
    rgv_st((char *)(d) + 0x20, vf22); /* sqc2       $vf22, 0x20($4) */
    rgv_st((char *)(d) + 0x30, vf23); /* sqc2      $vf23, 0x30($4) */
}
