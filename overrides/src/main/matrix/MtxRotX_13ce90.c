/* rg-override: replaces game/src/main/matrix/MtxRotX_13ce90.c sha256 eae518fa530d6c6c0d42cc56e191b3dd010a20648094c3a4f170c0758ef53c33
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

extern f32 Cosf_128d30(f32);
extern f32 Sinf_128fd0(f32);

/* m = rotation about X by a (identity built with vmr32 from vf0). */
void MtxRotX_13ce90(void *m, f32 a)
{  rg_u128 vf1 = 0; rg_u128 vf2 = 0; rg_u128 vf3 = 0;
    char *p = (char *)m;
    f32 c, s;
    vf1 = rgv_rot(vf1, RGV_XYZW, RGV_VF0);                             /* vmr32.xyzw vf1, vf0 */
    vf2 = rgv_rot(vf2, RGV_XYZW, vf1);                             /* vmr32.xyzw vf2, vf1 */
    vf3 = rgv_rot(vf3, RGV_XYZW, vf2);                             /* vmr32.xyzw vf3, vf2 */
    rgv_st(p + 0x30, RGV_VF0);                               /* sqc2 vf0, 0x30($16) */
    rgv_st(p + 0x20, vf1);                               /* sqc2 vf1, 0x20($16) */
    rgv_st(p + 0x10, vf2);                               /* sqc2 vf2, 0x10($16) */
    rgv_st(p, vf3);                                      /* sqc2 vf3, 0($16) (jal slot) */
    c = Cosf_128d30(a);                                     /* jal Cosf_128d30 */
    *(f32 *)(p + 0x28) = c;                                 /* swc1 $f0, 0x28($16) */
    *(f32 *)(p + 0x14) = c;                                 /* swc1 $f0, 0x14($16) (jal slot) */
    s = Sinf_128fd0(a);                                     /* jal Sinf_128fd0 */
    *(f32 *)(p + 0x18) = s;                                 /* swc1 $f0, 0x18($16) */
    *(f32 *)(p + 0x24) = -s;                                /* neg.s; swc1 $f0, 0x24($16) */
}
