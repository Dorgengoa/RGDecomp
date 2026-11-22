/* rgp:protos */
#define RGP_SELF_AnimKeyBlendMaterial_1559e0 1
#define RGP_SELF_InterVector_1559e0 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
/* VU0 code as mwcc intrinsics + file-scope VU0 register bindings (vu0_mmi_reg_binding).
 * Sony sceVu0InterVector: only the blocked spans use SDK macros from libvu0.h --
 * Vu0InterVectorLoad (asm scheduling barrier: lqc2 vf4 after the div.s),
 * Vu0ScaleF(t0, t, vf6) (bare mfc1 via t0), Vu0InterVectorAcc (vmulaw ACC-dest).
 * Proof: build/s88m/acc5/NOTES.md. */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */

#pragma optimization_level 3
#pragma vu0_mmi_reg_binding on

typedef rg_u128 u128_1559e0;

typedef u128_1559e0 __attribute__((aligned(4))) rgvb_v4_1559e0_t; /* rg:vu0bind vf4 */
/* #define v4_1559e0 RG_VU0_BIND_VF(4, rgvb_v4_1559e0_t)  (rg:vu0plain: a local of each function) */

typedef u128_1559e0 __attribute__((aligned(4))) rgvb_v5_1559e0_t; /* rg:vu0bind vf5 */
/* #define v5_1559e0 RG_VU0_BIND_VF(5, rgvb_v5_1559e0_t)  (rg:vu0plain: a local of each function) */

typedef u128_1559e0 __attribute__((aligned(4))) rgvb_v6_1559e0_t; /* rg:vu0bind vf6 */
/* #define v6_1559e0 RG_VU0_BIND_VF(6, rgvb_v6_1559e0_t)  (rg:vu0plain: a local of each function) */

typedef u128_1559e0 __attribute__((aligned(4))) rgvb_v7_1559e0_t; /* rg:vu0bind vf7 */
/* #define v7_1559e0 RG_VU0_BIND_VF(7, rgvb_v7_1559e0_t)  (rg:vu0plain: a local of each function) */

typedef u128_1559e0 __attribute__((aligned(4))) rgvb_v8_1559e0_t; /* rg:vu0bind vf8 */
/* #define v8_1559e0 RG_VU0_BIND_VF(8, rgvb_v8_1559e0_t)  (rg:vu0plain: a local of each function) */

typedef u128_1559e0 __attribute__((aligned(4))) rgvb_acc_1559e0_t; /* rg:vu0bind ACC */
/* #define acc_1559e0 RG_VU0_BIND_ACC(rgvb_acc_1559e0_t)  (rg:vu0plain: a local of each function) */


/* d = p1 * t + p2 * (1 - t)   (Sony sceVu0InterVector) */
static inline void InterVector_1559e0(rg_u128 *rgp_vf4, rg_u128 *rgp_vf5, rg_u128 *rgp_vf6, rg_u128 *rgp_vf7, rg_u128 *rgp_vf8, rg_u128 *rgp_acc, rg_u128 *rgp_g8, void *d, void *p1, void *p2, f32 t)
{

    u128_1559e0 *a = (u128_1559e0 *)(s32)p1;
    u128_1559e0 *b;

    a = (u128_1559e0 *)(s32)a;
    b = (u128_1559e0 *)(s32)p2;
    *rgp_vf4 = rgv_ld((const void *)(b));
    *rgp_vf5 = *a;
    do { *rgp_g8 = rgv_wf(*rgp_g8, (t)); *rgp_vf6 = *rgp_g8; } while (0);
    *rgp_vf7 = rgv_sub(*rgp_vf7, RGV_XYZW, *rgp_vf5, *rgp_vf4);
    *rgp_acc = rgv_mulbc(*rgp_acc, RGV_XYZW, *rgp_vf4, RGV_VF0, RGV_FW);
    *rgp_vf8 = rgv_maddbc(*rgp_vf8, RGV_XYZW, *rgp_acc, *rgp_vf7, *rgp_vf6, RGV_FX);
    *(u128_1559e0 *)d = *rgp_vf8;

}

typedef struct Out1559e0 {
    f32 a;
    f32 b;
    u8 pad8[8];
    u128_1559e0 v10;
    u128_1559e0 v20;
} Out1559e0;

typedef struct Tgt1559e0 {
    f32 a;
    f32 b;
    u8 pad8[8];
    u128_1559e0 v40;
    u128_1559e0 v50;
} Tgt1559e0;

/*rgp*/

void AnimKeyBlendMaterial_1559e0(Out1559e0 *arg0, f32 unused, f32 t, void *rgp_a1)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf7 = 0; rg_u128 vf8 = 0; rg_u128 vacc = 0; rg_u128 g_t0 = 0;
    Tgt1559e0 s __attribute__((aligned(16)));
    f32 f;
    f32 r;

    AnimKeyEvalMaterial_155af0(&s, (void *)rgp_a1, (float)unused);
    if (!(s.a <= 0.0f)) {
        if (!(arg0->a <= 0.0f)) {
            f = arg0->a + t;
            r = t / f;
            InterVector_1559e0(&vf4, &vf5, &vf6, &vf7, &vf8, &vacc, &g_t0, &arg0->v10, &s.v40, &arg0->v10, r);
            arg0->a = f;
        } else {
            arg0->v10 = s.v40;
            arg0->a = t;
        }
    }
    if (!(s.b <= 0.0f)) {
        if (!(arg0->b <= 0.0f)) {
            f = arg0->b + t;
            r = t / f;
            InterVector_1559e0(&vf4, &vf5, &vf6, &vf7, &vf8, &vacc, &g_t0, &arg0->v20, &s.v50, &arg0->v20, r);
            arg0->b = f;
        } else {
            arg0->v20 = s.v50;
            arg0->b = t;
        }
    }
}
