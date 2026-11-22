/* rgp:protos */
#define RGP_SELF_CopyXYZ 1
#define RGP_SELF_EffDefCmdObjRgba_19db50 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "vec.h"
/* EffDefCmdObjRgba_19db50 -- asm-free (s88m): the vu0inline.h Vu0CopyVectorXYZ helper is spelled with
 * mwcc VU0 intrinsics on file-scope vf0/vf1/vf2 register bindings.
 * - the double (s32) round trip on s keeps &v in a GPR (retail `addiu v0,sp,0x20; lqc2 vf2,0(v0)`).
 * - the trailing `if (ps) { ps = ...; }` under opt_dead_assignments off is a zero-word basic-block
 *   split standing in for the asm barrier: `li v0,1` stays after the sqc2 and p/&v colour v1/v0.
 * - bindings are `extern` so no .bss objects are emitted. */
#pragma opt_dead_assignments off

typedef rg_u128 u128;

#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_vz19db50_t; /* rg:vu0bind vf0 */
/* #define vz19db50 RG_VU0_BIND_VF(0, rgvb_vz19db50_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_va19db50_t; /* rg:vu0bind vf1 */
/* #define va19db50 RG_VU0_BIND_VF(1, rgvb_va19db50_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_vb19db50_t; /* rg:vu0bind vf2 */
/* #define vb19db50 RG_VU0_BIND_VF(2, rgvb_vb19db50_t)  (rg:vu0plain: a local of each function) */


static inline void CopyXYZ(rg_u128 *rgp_vf1, rg_u128 *rgp_vf2, void *d, void *s)
{

    u128 *pd = (u128 *)(u32)d;
    u128 *ps = (u128 *)(s32)(u32)s;
    ps = (u128 *)(s32)ps;
    *rgp_vf1 = *pd;
    *rgp_vf2 = *ps;
    *rgp_vf1 = rgv_addbc(*rgp_vf1, RGV_XYZ, *rgp_vf2, RGV_VF0, RGV_FX);
    *pd = *rgp_vf1;
    if (ps) { ps = (u128 *)(s32)(u32)ps; }

}

typedef struct Obj {
    u8 pad0[0x20];
    s32 f20;
    u8 pad24[0x1C];
    u32 f40;
    void *f44;
} Obj;

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

s32 EffDefCmdObjRgba_19db50(void *arg0, s32 arg1, Obj **arg2)
{  rg_u128 vf1 = 0; rg_u128 vf2 = 0;
    Vec4 v __attribute__((aligned(16)));
    Obj *o;
    void *p;
    void *q;

    o = *arg2;
    o->f40 = 7;
    VariantReadVec3_15f6c0(&v, arg0);
    p = o->f44;
    switch ((s32)p) {
    case 0:
        switch (o->f40) {
        case 1:
            q = MemStackNew_14e230(0x40, o->f20);
            if (q != NULL) {
                q = EffectParamCtorPos_19da60(q);
            }
            o->f44 = q;
            break;
        case 2:
            q = MemStackNew_14e230(0x40, o->f20);
            if (q != NULL) {
                q = EffectParamCtorRot_19da10(q);
            }
            o->f44 = q;
            break;
        case 3:
            q = MemStackNew_14e230(0x40, o->f20);
            if (q != NULL) {
                q = EffectParamCtorScl_19d9c0(q);
            }
            o->f44 = q;
            break;
        case 4:
            q = MemStackNew_14e230(0x40, o->f20);
            if (q != NULL) {
                q = EffectParamCtorCol_19d950(q);
            }
            o->f44 = q;
            break;
        case 5:
            q = MemStackNew_14e230(0x40, o->f20);
            if (q != NULL) {
                q = EffectParamCtorAlpha_19d900(q);
            }
            o->f44 = q;
            break;
        case 6:
            q = MemStackNew_14e230(0x40, o->f20);
            if (q != NULL) {
                q = EffectParamCtorTexUv_19d8b0(q);
            }
            o->f44 = q;
            break;
        case 7:
            q = MemStackNew_14e230(0x40, o->f20);
            if (q != NULL) {
                q = EffectParamCtorRgba_19d840(q);
            }
            o->f44 = q;
            break;
        }
        p = o->f44;
    }
    if (p == NULL) {
        return 0;
    }
    CopyXYZ(&vf1, &vf2, (u8 *)p + 0x20, &v);
    return 1;
}
