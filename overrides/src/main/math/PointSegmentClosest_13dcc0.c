/* rg-override: replaces game/src/main/math/PointSegmentClosest_13dcc0.c sha256 187a17c2abf59dfa169c8c311ab9507f2f94e6fee889c59c7cfa344b2229bd13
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

extern f32 VecDistance_13d3d0(const void *a, const void *b);

/* Closest point on segment a-b to p, written to *out; returns its distance
   from p.  Off the ends, the nearer endpoint is chosen by distance. */
f32 PointSegmentClosest_13dcc0(const void *p, const void *a, const void *b, void *out)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf7 = 0; float vq = 0.0f; rg_u128 g_t0 = 0;
    u8 pa[16];                                          /* sp+0x90 */
    u8 pb[16];                                          /* sp+0x80 */
    u8 tv[16];                                          /* sp+0x70 */
    u8 ab[16];                                          /* sp+0x60 */
    f32 len, len2, t, d1, d2;
    u8 q[16];

    rg_vsub(&vf4, &vf5, &vf6, pa, a, p);
    rg_vsub(&vf4, &vf5, &vf6, pb, b, p);
    rg_vsub(&vf4, &vf5, &vf6, ab, pb, pa);
    rg_vlensq(&vf4, &vf5, &vf6, &vf7, ab);
    vq = rgv_sqrt(vf5, RGV_FX);                            /* vsqrt Q, vf5x; vwaitq */
    len = vq;                                /* cfc2 $2, vi22; mtc1 $2, $f0 */
    len2 = len * len;                                   /* mul.s $f1, $f0, $f0 */
    t = -rg_vdot(&vf4, &vf5, pa, ab) / len2;                        /* neg.s; div.s $f1 */
    if (t < 0.0f || !(t <= 1.0f)) {                     /* c.lt.s; bc1tl / c.le.s 1.0; bc1tl */
        d1 = VecDistance_13d3d0(p, a);                  /* $f20 */
        d2 = VecDistance_13d3d0(p, b);
        if (d1 < d2) {                                  /* c.lt.s; bc1fl (slot lq $2, 0($17)) */
            __builtin_memcpy(q, a, 16);                 /* lq $2, 0($18) */
            __builtin_memcpy(out, q, 16);               /* sq $2, 0($16) */
            return d1;
        }
        __builtin_memcpy(q, b, 16);
        __builtin_memcpy(out, q, 16);
        return d2;
    }
    rg_vscale(&vf4, &vf5, &vf6, &g_t0, tv, ab, t);                               /* tv = ab * t */
    rg_vadd(&vf4, &vf5, &vf6, tv, pa, tv);                                /* tv = (a - p) + tv */
    rg_vadd(&vf4, &vf5, &vf6, out, tv, p);                                /* out = tv + p */
    rg_vlensq(&vf4, &vf5, &vf6, &vf7, tv);
    vq = rgv_sqrt(vf5, RGV_FX);                            /* vsqrt Q, vf5x; vwaitq */
    return vq;                               /* cfc2 $2, vi22; mtc1 $2, $f0 */
}
