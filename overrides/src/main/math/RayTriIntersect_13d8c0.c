/* rg-override: replaces game/src/main/math/RayTriIntersect_13d8c0.c sha256 e298a37c227a20d31d63822a311a14bd94e4f7ab5596b538126c97199048bd64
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

static inline void rg_vadd(rg_u128 *rgp_vf4, rg_u128 *rgp_vf5, rg_u128 *rgp_vf6, void *d, const void *a, const void *b)
{

    *rgp_vf4 = rgv_ld(a);                                  /* lqc2 vf4, a */
    *rgp_vf5 = rgv_ld(b);                                  /* lqc2 vf5, b */
    *rgp_vf6 = rgv_add(*rgp_vf6, RGV_XYZW, *rgp_vf4, *rgp_vf5); /* vadd.xyzw vf6, vf4, vf5 */
    rgv_st(d, *rgp_vf6);                                  /* sqc2 vf6, d */

}

static inline void rg_vscale(rg_u128 *rgp_vf4, rg_u128 *rgp_vf5, rg_u128 *rgp_vf6, rg_u128 *rgp_g8, void *d, const void *a, f32 s)
{

    *rgp_vf4 = rgv_ld(a);                                  /* lqc2 vf4, a */
    *rgp_g8 = rgv_wf(*rgp_g8, s);                                  /* mfc1 $8, s */
    *rgp_vf5 = *rgp_g8;                                 /* qmtc2 $8, vf5 */
    *rgp_vf6 = rgv_mulbc(*rgp_vf6, RGV_XYZW, *rgp_vf4, *rgp_vf5, RGV_FX);    /* vmulx.xyzw vf6, vf4, vf5x */
    rgv_st(d, *rgp_vf6);                                  /* sqc2 vf6, d */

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

extern s32 PointInTriangle_13d720(const void *p, const void *a, const void *b,
                                  const void *c, const void *n);

/* Project along (p0 - o) onto the plane through p1 with normal n:
   hit = o + (p0 - o) * dot(n, p1 - o) / dot(n, p0 - o), written to *hit, then
   test it against triangle (p1, p2, p3).  Returns 0 when the direction is
   parallel to the plane. */
s32 RayTriIntersect_13d8c0(const void *o, const void *p0, const void *p1, const void *p2,
                           const void *p3, const void *n, void *hit)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 g_t0 = 0;
    u8 d0[16], d1[16], d2[16], d3[16];                  /* sp+0x40, 0x30, 0x20, 0x10 */
    f32 num, den, t;

    rg_vsub(&vf4, &vf5, &vf6, d0, p0, o);
    rg_vsub(&vf4, &vf5, &vf6, d1, p1, o);
    rg_vsub(&vf4, &vf5, &vf6, d2, p2, o);
    rg_vsub(&vf4, &vf5, &vf6, d3, p3, o);
    num = -rg_vdot(&vf4, &vf5, n, d1);                              /* neg.s $f1, $f0 */
    den = rg_vdot(&vf4, &vf5, n, d0);                               /* $f2 */
    if (0.0f == den)                                    /* c.eq.s; bc1fl */
        return 0;
    t = -num / den;                                     /* neg.s $f0, $f1 (slot); div.s */
    rg_vscale(&vf4, &vf5, &vf6, &g_t0, hit, d0, t);
    rg_vadd(&vf4, &vf5, &vf6, hit, hit, o);
    return PointInTriangle_13d720(hit, p1, p2, p3, n);
}
