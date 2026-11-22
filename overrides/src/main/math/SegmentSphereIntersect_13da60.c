/* rg-override: replaces game/src/main/math/SegmentSphereIntersect_13da60.c sha256 8a97bd4f3f1a3a0941f0f371887d1142c12992f80f7cf38aaeb89e2497b50f1b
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

/* Intersect segment a->b with the sphere of radius r at the origin.  Writes
   the 0..2 hit points (a + t * (b - a), 0 <= t <= 1; a tangent hit is written
   whatever t is) to out[] and returns their count. */
s32 SegmentSphereIntersect_13da60(const void *a, const void *b, void *out, f32 r)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf7 = 0; rg_u128 g_t0 = 0;
    u8 tmp[16];                                         /* sp+0x00 */
    u8 dir[16];                                         /* sp+0x10 */
    f32 rr, dd, bd, aa, c, disc, sq, t1, t2, nb;
    s32 n;

    rg_vsub(&vf4, &vf5, &vf6, dir, b, a);                                 /* dir = b - a */
    rr = r * r;                                         /* mul.s $f0, $f12, $f12 */
    dd = rg_vlensq(&vf4, &vf5, &vf6, &vf7, dir);                                /* $f4 */
    bd = rg_vdot(&vf4, &vf5, dir, a);                               /* $f2 */
    aa = rg_vlensq(&vf4, &vf5, &vf6, &vf7, a);                                  /* $f1 */
    c = aa - rr;                                        /* sub.s $f0, $f1, $f0 */
    disc = bd * bd - dd * c;                            /* mula.s $f2,$f2; msub.s $f1, $f4, $f0 */
    if (disc < 0.0f)                                    /* c.lt.s; bc1fl (slot: nb = -bd) */
        return 0;
    nb = -bd;
    sq = __builtin_sqrtf(disc);                         /* sqrt.s $f2, $f1 */
    t1 = (nb - sq) / dd;                                /* sub.s; div.s $f1 */
    t2 = (nb + sq) / dd;                                /* add.s; div.s $f2 */
    if (0.0f == disc) {                                 /* c.eq.s $f3(0), $f1; bc1f */
        rg_vscale(&vf4, &vf5, &vf6, &g_t0, tmp, dir, t1);
        rg_vadd(&vf4, &vf5, &vf6, out, a, tmp);
        return 1;
    }
    n = 0;
    if (!(t1 < 0.0f)) {                                 /* c.lt.s; bc1t */
        if (t1 <= 1.0f) {                               /* c.le.s; bc1f */
            rg_vscale(&vf4, &vf5, &vf6, &g_t0, tmp, dir, t1);
            rg_vadd(&vf4, &vf5, &vf6, out, a, tmp);
            n = n + 1;
        }
    }
    if (t2 < 0.0f)                                      /* c.lt.s; bc1t out */
        return n;
    if (!(t2 <= 1.0f))                                  /* c.le.s; bc1f out */
        return n;
    rg_vscale(&vf4, &vf5, &vf6, &g_t0, tmp, dir, t2);
    rg_vadd(&vf4, &vf5, &vf6, (char *)out + (n << 4), a, tmp);            /* sll $3, $2, 4; addu $3, $6, $3 */
    return n + 1;
}
