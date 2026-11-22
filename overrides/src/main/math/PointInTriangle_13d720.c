/* rg-override: replaces game/src/main/math/PointInTriangle_13d720.c sha256 fdf0dd1e0e07cbbaccca45f23fbc6f854a22954b09923899a3e6fd7b8c2517bd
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

static inline f32 rg_vdot(rg_u128 *rgp_vf4, rg_u128 *rgp_vf5, const void *a, const void *b)
{

    *rgp_vf4 = rgv_ld(a);                                  /* lqc2 vf4, a */
    *rgp_vf5 = rgv_ld(b);                                  /* lqc2 vf5, b */
    *rgp_vf5 = rgv_mul(*rgp_vf5, RGV_XYZ, *rgp_vf4, *rgp_vf5);  /* vmul.xyz vf5, vf4, vf5 */
    *rgp_vf5 = rgv_addbc(*rgp_vf5, RGV_X, *rgp_vf5, *rgp_vf5, RGV_FY);       /* vaddy.x vf5, vf5, vf5y */
    *rgp_vf5 = rgv_addbc(*rgp_vf5, RGV_X, *rgp_vf5, *rgp_vf5, RGV_FZ);       /* vaddz.x vf5, vf5, vf5z */
    return rgv_f(*rgp_vf5, 0);                           /* qmfc2 $2, vf5; mtc1 $2, $fN */

}

static inline f32 rg_vlensq(const void *a)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf7 = 0;
    vf4 = rgv_ld(a);                                  /* lqc2 vf4, a */
    vf4 = rgv_mul(vf4, RGV_XYZ, vf4, vf4);  /* vmul.xyz vf4, vf4, vf4 */
    vf5 = rgv_rot(vf5, RGV_XY, vf4);                           /* vmr32.xy vf5, vf4 */
    vf6 = rgv_rot(vf6, RGV_X, vf5);                            /* vmr32.x vf6, vf5 */
    vf7 = rgv_add(vf7, RGV_X, vf4, vf5);    /* vadd.x vf7, vf4, vf5 */
    vf5 = rgv_add(vf5, RGV_X, vf6, vf7);    /* vadd.x vf5, vf6, vf7 */
    return rgv_f(vf5, 0);                           /* qmfc2 $2, vf5; mtc1 $2, $fN */
}

extern void sceVu0OuterProduct(void *d, void *a, void *b);

/* 1 when p lies inside triangle (a, b, c) seen along normal n: the three edge
   cross products all have dot(., n) >= 0, or all <= 0. */
s32 PointInTriangle_13d720(const void *p, const void *a, const void *b, const void *c,
                           const void *n)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0;
    u8 pa[16], pb[16], pc[16], ab[16], bc[16], ca[16];  /* sp+0xA0 .. sp+0x50 */
    u8 x0[16], x1[16], x2[16];                          /* sp+0x40, 0x30, 0x20 */
    f32 d0, d1, d2;

    rg_vsub(&vf4, &vf5, &vf6, pa, p, a);                                  /* sp+0xA0 */
    rg_vsub(&vf4, &vf5, &vf6, pb, p, b);                                  /* sp+0x90 */
    rg_vsub(&vf4, &vf5, &vf6, pc, p, c);                                  /* sp+0x80 */
    rg_vsub(&vf4, &vf5, &vf6, ab, b, a);                                  /* sp+0x70 */
    rg_vsub(&vf4, &vf5, &vf6, bc, c, b);                                  /* sp+0x60 */
    rg_vsub(&vf4, &vf5, &vf6, ca, a, c);                                  /* sp+0x50 */
    sceVu0OuterProduct(x0, ab, pa);
    sceVu0OuterProduct(x1, bc, pb);
    sceVu0OuterProduct(x2, ca, pc);
    d0 = rg_vdot(&vf4, &vf5, x0, n);                                /* $f3 */
    d1 = rg_vdot(&vf4, &vf5, x1, n);                                /* $f2 */
    d2 = rg_vdot(&vf4, &vf5, x2, n);                                /* $f1 */
    if (!(d0 < 0.0f) && !(d1 < 0.0f) && !(d2 < 0.0f))   /* c.lt.s; bc1t x3 */
        return 1;
    if (!(d0 <= 0.0f))                                  /* c.le.s; bc1fl (slot $2 = 0) */
        return 0;
    if (!(d1 <= 0.0f))
        return 0;
    if (!(d2 <= 0.0f))
        return 0;
    return 1;
}
