/* rg-override: replaces game/src/main/matrix/MtxLookAtKeepScale_13cc50.c sha256 ca274b5fca3e6b9104127b8b1412982cca53fee55395a064deff0433925c115e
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

extern f32 D_0047DE00, D_0047DE04, D_0047DE08, D_0047DE0C; /* -0x7370(gp).. = {0, 1, 0, 0} */
extern void sceVu0UnitMatrix(void *m);
extern void sceVu0OuterProduct(void *d, void *a, void *b);
extern void VecNormalize_13bd90(void *d, const void *s);
extern void MatScaleRows_13cf00(void *d, const void *s, const void *scale);

/* Row length of m->r[i].xyz via the VU0 square root (vsqrt Q; cfc2 vi22). */
static f32 rg_rowlen(rg_u128 *rgp_vf4, rg_u128 *rgp_vf5, rg_u128 *rgp_vf6, rg_u128 *rgp_vf7, float *rgp_q, const void *row)
{

    rg_vlensq(&*rgp_vf4, &*rgp_vf5, &*rgp_vf6, &*rgp_vf7, row);
    *rgp_q = rgv_sqrt(*rgp_vf5, RGV_FX);                            /* vsqrt Q, vf5x; vwaitq */
    return *rgp_q;                               /* cfc2 $2, vi22; mtc1 $2, $f0 */

}

/* Re-aim the 3x3 part of m at target (from m's translation row), with world
   up (0,1,0), keeping each row's original length.  Rows 0-2 are rewritten;
   row 3 (translation) is untouched. */
void MtxLookAtKeepScale_13cc50(void *m, const void *target)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf7 = 0; float vq = 0.0f;
    char *pm = (char *)m;
    f32 sc[4];                                          /* sp+0xC0 */
    f32 tmpm[16];                                       /* sp+0x40 (unit matrix, unused) */
    f32 r[16];                                          /* sp+0x80: rows 0x80 0x90 0xA0 0xB0 */
    f32 up[4];                                          /* sp+0x30 */

    sc[0] = rg_rowlen(&vf4, &vf5, &vf6, &vf7, &vq, pm);                              /* sw $2, 0xC0($29) */
    sc[1] = rg_rowlen(&vf4, &vf5, &vf6, &vf7, &vq, pm + 0x10);                       /* sw $2, 0xC4($29) */
    sc[2] = rg_rowlen(&vf4, &vf5, &vf6, &vf7, &vq, pm + 0x20);                       /* sw $2, 0xC8($29) */
    sc[3] = 0.0f;                                       /* 0xCC is never written by retail */
    sceVu0UnitMatrix(r);                                /* jal sceVu0UnitMatrix(sp+0x80) */
    sceVu0UnitMatrix(tmpm);                             /* jal sceVu0UnitMatrix(sp+0x40) */
    up[0] = D_0047DE00;
    up[1] = D_0047DE04;
    up[2] = D_0047DE08;
    up[3] = D_0047DE0C;
    rg_vsub(&vf4, &vf5, &vf6, &r[8], target, pm + 0x30);                  /* sp+0xA0 = target - m.r[3] */
    *(u32 *)&r[11] = 0;                                 /* sw $0, 0xAC($29) (jal slot) */
    VecNormalize_13bd90(&r[8], &r[8]);
    sceVu0OuterProduct(&r[0], up, &r[8]);               /* row0 = up x fwd */
    VecNormalize_13bd90(&r[0], &r[0]);
    sceVu0OuterProduct(&r[4], &r[8], &r[0]);            /* row1 = fwd x row0 */
    MatScaleRows_13cf00(r, r, sc);
    __builtin_memcpy(pm, &r[0], 16);                    /* lq/sq rows 0..2 */
    __builtin_memcpy(pm + 0x10, &r[4], 16);
    __builtin_memcpy(pm + 0x20, &r[8], 16);
}
