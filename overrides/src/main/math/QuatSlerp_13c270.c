/* rg-override: replaces game/src/main/math/QuatSlerp_13c270.c sha256 e899747362818fcdfd0762a9b06e8ae1a3d175de7ae1fe029128c77e12ddab50
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal fold) plain vector math: tools/vu0/vu0plain.py's translation of this override's former VU0-model
 * text (RG_VU0_PLAIN folded, docs/NATIVE-CPU.md section 10); edit it as ordinary C. */
#include "types.h"

extern f32 D_0047D268;                                  /* -0x7F08(gp) = 0.97 */
extern f32 Acosf_129178(f32);
extern f32 Sinf_128fd0(f32);

/* Load f into vfN.x the way the listing does: mfc1 $8, f; qmtc2 $8, vfN. */
static void rg_f2vf__r5(rg_u128 *rgp_vf5, rg_u128 *rgp_g8, f32 f)
{

    *rgp_g8 = rgv_wf(*rgp_g8, f);
    *rgp_vf5 = *rgp_g8;

}



/* Load f into vfN.x the way the listing does: mfc1 $8, f; qmtc2 $8, vfN. */
static void rg_f2vf__r11(rg_u128 *rgp_vf11, rg_u128 *rgp_g8, f32 f)
{

    *rgp_g8 = rgv_wf(*rgp_g8, f);
    *rgp_vf11 = *rgp_g8;

}



/* Load f into vfN.x the way the listing does: mfc1 $8, f; qmtc2 $8, vfN. */
static void rg_f2vf__r12(rg_u128 *rgp_vf12, rg_u128 *rgp_g8, f32 f)
{

    *rgp_g8 = rgv_wf(*rgp_g8, f);
    *rgp_vf12 = *rgp_g8;

}

/* out = slerp(a, b, t) on the shorter arc; above cos 0.97 it is a normalised
   lerp instead. */
void QuatSlerp_13c270(void *out, const void *a, const void *b, f32 t)
{  rg_u128 vf1 = 0; rg_u128 vf2 = 0; rg_u128 vf3 = 0; rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf11 = 0; rg_u128 vf12 = 0; float vq = 0.0f; rg_u128 g_t0 = 0;
    u8 qa[16];                                          /* sp+0x40 */
    u8 qb[16];                                          /* sp+0x30 */
    f32 d, u, th, s, invs, ka, kb;

    __builtin_memcpy(qa, a, 16);                        /* lq $5, 0($5); sq $5, 0x40($29) */
    __builtin_memcpy(qb, b, 16);                        /* lq $3, 0($6); sq $3, 0x30($29) */
    vf4 = rgv_ld(qa);                                 /* lqc2 vf4, 0x40(sp) */
    vf5 = rgv_ld(qb);                                 /* lqc2 vf5, 0x30(sp) */
    vf5 = rgv_mul(vf5, RGV_XYZW, vf4, vf5); /* vmul.xyzw vf5, vf4, vf5 */
    vf5 = rgv_addbc(vf5, RGV_X, vf5, vf5, RGV_FY);       /* vaddy.x vf5, vf5, vf5y */
    vf5 = rgv_addbc(vf5, RGV_X, vf5, vf5, RGV_FZ);       /* vaddz.x vf5, vf5, vf5z */
    vf5 = rgv_addbc(vf5, RGV_X, vf5, vf5, RGV_FW);       /* vaddw.x vf5, vf5, vf5w */
    d = rgv_f(vf5, 0);                              /* qmfc2 $2, vf5; mtc1 $2, $f12 */
    if (d < 0.0f) {                                     /* c.lt.s; bc1fl */
        d = -d;                                         /* neg.s $f12, $f12 */
        vf4 = rgv_ld(qb);                             /* lqc2 vf4, 0($4=sp+0x30) */
        rg_f2vf__r5(&vf5, &g_t0, -1.0f);                              /* mfc1 $8, -1.0; qmtc2 $8, vf5 */
        vf6 = rgv_mulbc(vf6, RGV_XYZW, vf4, vf5, RGV_FX); /* vmulx.xyzw vf6, vf4, vf5x */
        rgv_st(qb, vf6);                             /* sqc2 vf6, 0($4) */
    }
    u = 1.0f - t;                                       /* sub.s $f21, 1.0, $f22 */
    if (!(d <= D_0047D268)) {                           /* c.le.s; bc1f (slot $3 = 1) */
        /* normalised lerp */
        vf1 = rgv_ld(qa);                             /* lqc2 vf1, 0x40(sp) */
        rg_f2vf__r11(&vf11, &g_t0, u);                                 /* mfc1 $8, $f21; qmtc2 $8, vf11 */
        vf2 = rgv_ld(qb);                             /* lqc2 vf2, 0x30(sp) */
        rg_f2vf__r12(&vf12, &g_t0, t);                                 /* mfc1 $8, $f22; qmtc2 $8, vf12 */
        vf1 = rgv_mulbc(vf1, RGV_XYZW, vf1, vf11, RGV_FX); /* vmulx.xyzw vf1, vf1, vf11x */
        vf2 = rgv_mulbc(vf2, RGV_XYZW, vf2, vf12, RGV_FX); /* vmulx.xyzw vf2, vf2, vf12x */
        vf3 = rgv_add(vf3, RGV_XYZW, vf1, vf2); /* vadd.xyzw vf3, vf1, vf2 */
        vf5 = rgv_mul(vf5, RGV_XYZW, vf3, vf3); /* vmul.xyzw vf5, vf3, vf3 */
        vf5 = rgv_addbc(vf5, RGV_X, vf5, vf5, RGV_FY);   /* vaddy.x vf5, vf5, vf5y */
        vf5 = rgv_addbc(vf5, RGV_X, vf5, vf5, RGV_FZ);   /* vaddz.x vf5, vf5, vf5z */
        vf5 = rgv_addbc(vf5, RGV_X, vf5, vf5, RGV_FW);   /* vaddw.x vf5, vf5, vf5w */
        vq = rgv_sqrt(vf5, RGV_FX);                        /* .word 0x4A0503BD = vsqrt Q, vf5x; vwaitq */
        vf5 = rgv_adds(vf5, RGV_X, RGV_VF0, vq); /* .word 0x4B000160 = vaddq.x vf5, vf0, Q */
        vq = rgv_div(RGV_VF0, RGV_FW, vf5, RGV_FX);             /* .word 0x4A6503BC = vdiv Q, vf0w, vf5x */
        vf6 = rgv_sub(vf6, RGV_XYZW, RGV_VF0, RGV_VF0); /* vsub.xyzw vf6, vf0, vf0 */
        vf6 = rgv_muls(vf6, RGV_XYZW, vf3, vq); /* .word 0x4BE0199C = vmulq.xyzw vf6, vf3, Q */
        rgv_st(out, vf6);                            /* sqc2 vf6, 0($16) */
        return;
    }
    th = Acosf_129178(d);                               /* jal Acosf_129178 ($f12 = d) */
    s = Sinf_128fd0(th);
    invs = 1.0f / s;                                    /* div.s $f21, 1.0, $f0 */
    ka = Sinf_128fd0(u * th);                           /* mul.s $f12, $f21, $f20 (before the div) */
    ka = invs * ka;                                     /* mul.s $f20, $f21, $f0 (jal slot) */
    kb = Sinf_128fd0(t * th);                           /* mul.s $f12, $f22, $f20 */
    kb = invs * kb;                                     /* mul.s $f0, $f21, $f0 */
    vf1 = rgv_ld(qa);                                 /* lqc2 vf1, 0x40(sp) */
    rg_f2vf__r11(&vf11, &g_t0, ka);                                    /* mfc1 $8, $f20; qmtc2 $8, vf11 */
    vf2 = rgv_ld(qb);                                 /* lqc2 vf2, 0x30(sp) */
    rg_f2vf__r12(&vf12, &g_t0, kb);                                    /* mfc1 $8, $f0; qmtc2 $8, vf12 */
    vf1 = rgv_mulbc(vf1, RGV_XYZW, vf1, vf11, RGV_FX);   /* vmulx.xyzw vf1, vf1, vf11x */
    vf2 = rgv_mulbc(vf2, RGV_XYZW, vf2, vf12, RGV_FX);   /* vmulx.xyzw vf2, vf2, vf12x */
    vf3 = rgv_add(vf3, RGV_XYZW, vf1, vf2); /* vadd.xyzw vf3, vf1, vf2 */
    rgv_st(out, vf3);                                /* sqc2 vf3, 0($16) */
}
