/* rg-override: replaces game/src/main/matrix/MatRotateVu0_13bc20.c sha256 ee7c4187a31ec78dc9904a45e2ad025c5b393f4742a13e4b709bddc56091bf91
 * why: asm body (asmexclude); C port on the VU0 model, `vcallms 0x0` runs the retail VU0
 * microprogram (uploaded by GfxSysInit) on the shared register file (src/ps2/vu0_micro.c);
 * RG_VU0_LOCAL (RG_VU0_MODE local/native): the program as native C instead */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

/* m = m * R(*rot): the microprogram builds R from the Euler angles in vf2
   with unit scale (vf1.xyz = 1) and zero translation (vf3 = 0); each row of m
   is then multiplied through vf4..vf7 in place. */
/* native: R from the microprogram as C (src/sce/vu0/vu0_srt.c), then the
   listing's row products in the same operation order (docs/NATIVE-CPU.md) */
void MatRotateVu0_13bc20(void *m, void *rot)
{ 
    rgv4 one, zero, vr, R[4], row[4], out[4];
    int i, k;
    __builtin_memcpy(&vr, rot, 16);                   /* lqc2 $vf2, 0x0($5) */
    for (k = 0; k < 4; k++) {
        one.u[k] = rgm_add(0, 0x3F800000u);        /* vaddw.xyz $vf1, $vf0, $vf0w */
        zero.u[k] = rgm_mul(k == 3 ? 0x3F800000u : 0, 0); /* vmulx.xyzw $vf3, $vf0, $vf0x */
    }
    rgv_srt(R, &one, &vr, &zero);                  /* vcallms 0x0; vnop */
    __builtin_memcpy(row, m, 64);                     /* lqc2 $vf10..$vf13 */
    for (i = 0; i < 4; i++)
        for (k = 0; k < 4; k++) {
            rgm_u32 acc = rgm_mul(R[0].u[k], row[i].u[0]);         /* vmulax  ACC, vf4, rowx */
            acc = rgm_add(acc, rgm_mul(R[1].u[k], row[i].u[1]));  /* vmadday ACC, vf5, rowy */
            if (i < 3) {
                out[i].u[k] = rgm_add(acc, rgm_mul(R[2].u[k], row[i].u[2])); /* vmaddz */
            } else {
                acc = rgm_add(acc, rgm_mul(R[2].u[k], row[i].u[2]));         /* vmaddaz */
                out[i].u[k] = rgm_add(acc, rgm_mul(R[3].u[k], row[i].u[3])); /* vmaddw */
            }
        }
    __builtin_memcpy(m, out, 64);                     /* sqc2 $vf20..$vf23 */
}
