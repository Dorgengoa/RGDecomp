/* rg-override: replaces game/src/main/matrix/MtxYawFaceTarget_13cb30.c sha256 74b0dadff57a5d5a5eb9aac6a4fd9cf767d8d18904be7ed3463644314dffdb1d
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

/* The listing inlines libvu0-style vector macros with fixed registers; each
   helper is one such macro, instruction for instruction. */
static inline void rg_vsub(rg_u128 *rgp_vf4, rg_u128 *rgp_vf5, rg_u128 *rgp_vf6, void *d, const void *a, const void *b)
{

    *rgp_vf4 = rgv_ld(a);                                  /* lqc2 vf4, a */
    *rgp_vf5 = rgv_ld(b);                                  /* lqc2 vf5, b */
    *rgp_vf6 = rgv_sub(*rgp_vf6, RGV_XYZW, *rgp_vf4, *rgp_vf5); /* vsub.xyzw vf6, vf4, vf5 */
    rgv_st(d, *rgp_vf6);                                  /* sqc2 vf6, d */

}

static inline void rg_vadd(void *d, const void *a, const void *b)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0;
    vf4 = rgv_ld(a);                                  /* lqc2 vf4, a */
    vf5 = rgv_ld(b);                                  /* lqc2 vf5, b */
    vf6 = rgv_add(vf6, RGV_XYZW, vf4, vf5); /* vadd.xyzw vf6, vf4, vf5 */
    rgv_st(d, vf6);                                  /* sqc2 vf6, d */
}

static inline void rg_vscale(void *d, const void *a, f32 s)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 g_t0 = 0;
    vf4 = rgv_ld(a);                                  /* lqc2 vf4, a */
    g_t0 = rgv_wf(g_t0, s);                                  /* mfc1 $8, s */
    vf5 = g_t0;                                 /* qmtc2 $8, vf5 */
    vf6 = rgv_mulbc(vf6, RGV_XYZW, vf4, vf5, RGV_FX);    /* vmulx.xyzw vf6, vf4, vf5x */
    rgv_st(d, vf6);                                  /* sqc2 vf6, d */
}

static inline f32 rg_vdot(const void *a, const void *b)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0;
    vf4 = rgv_ld(a);                                  /* lqc2 vf4, a */
    vf5 = rgv_ld(b);                                  /* lqc2 vf5, b */
    vf5 = rgv_mul(vf5, RGV_XYZ, vf4, vf5);  /* vmul.xyz vf5, vf4, vf5 */
    vf5 = rgv_addbc(vf5, RGV_X, vf5, vf5, RGV_FY);       /* vaddy.x vf5, vf5, vf5y */
    vf5 = rgv_addbc(vf5, RGV_X, vf5, vf5, RGV_FZ);       /* vaddz.x vf5, vf5, vf5z */
    return rgv_f(vf5, 0);                           /* qmfc2 $2, vf5; mtc1 $2, $fN */
}

static inline f32 rg_vlensq(rg_u128 *rgp_vf4, rg_u128 *rgp_vf5, rg_u128 *rgp_vf6, rg_u128 *rgp_vf7, const void *a)
{

    *rgp_vf4 = rgv_ld(a);                                  /* lqc2 vf4, a */
    *rgp_vf4 = rgv_mul(*rgp_vf4, RGV_XYZ, *rgp_vf4, *rgp_vf4);  /* vmul.xyz vf4, vf4, vf4 */
    *rgp_vf5 = rgv_rot(*rgp_vf5, RGV_XY, *rgp_vf4);                           /* vmr32.xy vf5, vf4 */
    *rgp_vf6 = rgv_rot(*rgp_vf6, RGV_X, *rgp_vf5);                            /* vmr32.x vf6, vf5 */
    *rgp_vf7 = rgv_add(*rgp_vf7, RGV_X, *rgp_vf4, *rgp_vf5);    /* vadd.x vf7, vf4, vf5 */
    *rgp_vf5 = rgv_add(*rgp_vf5, RGV_X, *rgp_vf6, *rgp_vf7);    /* vadd.x vf5, vf6, vf7 */
    return rgv_f(*rgp_vf5, 0);                           /* qmfc2 $2, vf5; mtc1 $2, $fN */

}

extern void sceVu0UnitMatrix(void *m);
extern void VecNormalize_13bd90(void *d, const void *s);
extern void MatScaleRows_13cf00(void *d, const void *s, const void *scale);

static f32 rg_rowlen(rg_u128 *rgp_vf4, rg_u128 *rgp_vf5, rg_u128 *rgp_vf6, rg_u128 *rgp_vf7, float *rgp_q, const void *row)
{

    rg_vlensq(&*rgp_vf4, &*rgp_vf5, &*rgp_vf6, &*rgp_vf7, row);
    *rgp_q = rgv_sqrt(*rgp_vf5, RGV_FX);                            /* vsqrt Q, vf5x; vwaitq */
    return *rgp_q;                               /* cfc2 $2, vi22; mtc1 $2, $f0 */

}

/* Turn the 3x3 part of m to face target in the XZ plane (yaw only), keeping
   each row's original length: rows become (z,0,-x), (0,1,0), (x,0,z) of the
   normalised horizontal direction, scaled. */
void MtxYawFaceTarget_13cb30(void *m, const void *target)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf7 = 0; float vq = 0.0f;
    char *pm = (char *)m;
    f32 sc[4];                                          /* sp+0x70 */
    f32 r[16];                                          /* sp+0x30: rows 0x30 0x40 0x50 0x60 */
    f32 x, z;

    sc[0] = rg_rowlen(&vf4, &vf5, &vf6, &vf7, &vq, pm);                              /* sw $2, 0x70($29) */
    sc[1] = rg_rowlen(&vf4, &vf5, &vf6, &vf7, &vq, pm + 0x10);                       /* sw $2, 0x74($29) */
    sc[2] = rg_rowlen(&vf4, &vf5, &vf6, &vf7, &vq, pm + 0x20);                       /* sw $2, 0x78($29) */
    sc[3] = 0.0f;                                       /* 0x7C is never written by retail */
    sceVu0UnitMatrix(r);                                /* jal sceVu0UnitMatrix(sp+0x30) */
    rg_vsub(&vf4, &vf5, &vf6, &r[8], target, pm + 0x30);                  /* sp+0x50 = target - m.r[3] */
    *(u32 *)&r[9] = 0;                                  /* sw $0, 0x54($29) */
    *(u32 *)&r[11] = 0;                                 /* sw $0, 0x5C($29) (jal slot) */
    VecNormalize_13bd90(&r[8], &r[8]);
    z = r[10];                                          /* lwc1 $f0, 0x58($29) */
    x = r[8];                                           /* lwc1 $f1, 0x50($29) */
    r[0] = z;                                           /* swc1 $f0, 0x30($29) */
    r[10] = z;                                          /* swc1 $f0, 0x58($29) */
    r[2] = -x;                                          /* neg.s; swc1 $f0, 0x38($29) */
    r[8] = x;                                           /* swc1 $f1, 0x50($29) (jal slot) */
    MatScaleRows_13cf00(r, r, sc);
    __builtin_memcpy(pm, &r[0], 16);                    /* lq/sq rows 0..2 */
    __builtin_memcpy(pm + 0x10, &r[4], 16);
    __builtin_memcpy(pm + 0x20, &r[8], 16);
}
