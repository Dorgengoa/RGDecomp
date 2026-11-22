/* rg-override: replaces game/src/main/matrix/MatFromSRTVu0_13bc90.c sha256 dc7c3144e438d5d7735c2d1548e23bac1cc278fd6dff800b0110f469580044a2
 * why: asm body (asmexclude); C port on the VU0 model, `vcallms 0x0` runs the retail VU0
 * microprogram (uploaded by GfxSysInit) on the shared register file (src/ps2/vu0_micro.c);
 * RG_VU0_LOCAL (RG_VU0_MODE local/native): the program as native C instead */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

/* out = scale(*s) * rot(*r Euler angles) + translation(*t), as rows of a
   4x4 (vf4..vf7 from the microprogram at VU0 micro address 0). */
/* native: the microprogram as C (src/sce/vu0/vu0_srt.c, docs/NATIVE-CPU.md) */
void MatFromSRTVu0_13bc90(void *out, void *s, void *r, void *t)
{ 
    rgv4 vs, vr, vt, m[4];
    __builtin_memcpy(&vs, s, 16); /* lqc2 $vf1, 0x0($5) */
    __builtin_memcpy(&vr, r, 16); /* lqc2 $vf2, 0x0($6) */
    __builtin_memcpy(&vt, t, 16); /* lqc2 $vf3, 0x0($7) */
    rgv_srt(m, &vs, &vr, &vt); /* vcallms 0x0; vnop */
    __builtin_memcpy(out, m, 64); /* sqc2 $vf4..$vf7, 0x0..0x30($4) */
}
