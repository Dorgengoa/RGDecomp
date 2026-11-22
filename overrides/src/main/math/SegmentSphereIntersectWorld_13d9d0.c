/* rg-override: replaces game/src/main/math/SegmentSphereIntersectWorld_13d9d0.c sha256 0ce395b6ece15f8c724b620802841278bc130a8781fb1a2262c502f80e6c8eb2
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

extern s32 SegmentSphereIntersect_13da60(const void *a, const void *b, void *out, f32 r);

/* Segment a->b against the sphere c (centre c.xyz, radius c.w), in world
   space: the hits come back translated by c.  Returns the hit count. */
s32 SegmentSphereIntersectWorld_13d9d0(const void *c, const void *a, const void *b, void *out)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf15 = 0; rg_u128 vf16 = 0;
    u8 la[16];                                          /* sp+0x40 */
    u8 lb[16];                                          /* sp+0x30 */
    f32 r = ((const f32 *)c)[3];                        /* lwc1 $f12, 0xC($4) */
    s32 n, i;
    char *p;

    rg_vsub(&vf4, &vf5, &vf6, la, a, c);
    rg_vsub(&vf4, &vf5, &vf6, lb, b, c);
    n = SegmentSphereIntersect_13da60(la, lb, out, r);
    for (i = 0; i < n; i++) {                           /* slt; bnel (slot sll $3, $4, 4) */
        p = (char *)out + (i << 4);
        vf15 = rgv_ld(p);                             /* lqc2 vf15, 0($3) */
        vf16 = rgv_ld(c);                             /* lqc2 vf16, 0($17) */
        vf15 = rgv_add(vf15, RGV_XYZW, vf15, vf16); /* vadd.xyzw vf15, vf15, vf16 */
        rgv_st(p, vf15);                             /* sqc2 vf15, 0($3) */
    }
    return n;
}
