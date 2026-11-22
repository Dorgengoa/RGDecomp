/* rgp:protos */
#define RGP_SELF_CopyXYZ 1
#define RGP_SELF_ProjectileDrawModel_317640 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
typedef rg_s128 q;
typedef rg_u128 u128;
#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_vz317640_t; /* rg:vu0bind vf0 */
/* #define vz317640 RG_VU0_BIND_VF(0, rgvb_vz317640_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_va317640_t; /* rg:vu0bind vf1 */
/* #define va317640 RG_VU0_BIND_VF(1, rgvb_va317640_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_vb317640_t; /* rg:vu0bind vf2 */
/* #define vb317640 RG_VU0_BIND_VF(2, rgvb_vb317640_t)  (rg:vu0plain: a local of each function) */

typedef struct O { u8 pad0[0x100]; s32 x100; u8 pad104[0x1C]; u8 x120[1]; } O;
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/* VU0 CopyXYZ (vaddx.xyz d,s,vf0x; vf0.x == 0): replaces d.xyz, keeps d.w.
   Asm-free (s88m): intrinsics on extern vf0/vf1/vf2 bindings; volatile loads keep
   the dest-then-source lqc2 order; optimization_level 3 keeps &m[3] in a GPR. */
static inline void CopyXYZ(rg_u128 *rgp_vf1, rg_u128 *rgp_vf2, q *d, q *s)
{

    u128 *pd = (u128 *)d;
    u128 *ps = (u128 *)s;
    *rgp_vf1 = *(volatile u128 *)pd;
    *rgp_vf2 = *(volatile u128 *)ps;
    *rgp_vf1 = rgv_addbc(*rgp_vf1, RGV_XYZ, *rgp_vf2, RGV_VF0, RGV_FX);
    *pd = *rgp_vf1;

}
typedef struct S00317640 {
    u8 pad0[0x180];
    q pos;
    f32 scale;
    u8 pad194[0x2C];
    O *unk1C0;
} S00317640;
#pragma optimization_level 3
void ProjectileDrawModel_317640(S00317640 *arg0)
{  rg_u128 vf1 = 0; rg_u128 vf2 = 0;
    f32 m[4][4] __attribute__((aligned(16)));
    if (arg0->unk1C0 != NULL) {
        MtxIdentity_13d2e0(m);
        CopyXYZ(&vf1, &vf2, (q *)m[3], &arg0->pos);
        { f32 f = arg0->scale; m[0][0] = f; m[1][1] = f; m[2][2] = f; }
        ModelSetRootMatrix_1512e0(arg0->unk1C0, m);
        ModelDraw_14f6d0(arg0->unk1C0, GetDrawCtx_15de80(), arg0->unk1C0->x120);
        { O *p = arg0->unk1C0; p->x100 = 0; ModelDetachRootFrames_151460(p); }
    }
}
