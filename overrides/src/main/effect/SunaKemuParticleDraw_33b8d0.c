/* rg-override: replaces game/src/main/effect/SunaKemuParticleDraw_33b8d0.c sha256 d9dbf34708abba83872807909ceb1177468e2436239ee43db28a00f323f55702
 * why: emufinal lane world2d: GsPkt builder calls rewritten on the native 2D API rg2d (contract C1) */
/* rgp:protos */
#define RGP_SELF_SunaKemuParticleDraw_33b8d0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
extern f32 D_0047F640;
extern f32 D_0047F644;
extern f32 D_0047F648;
extern f32 D_0047F64C;

void SunaKemuParticleDraw_33b8d0(f32 *arg0, f32 *arg1, s32 arg2)
{
    s32 spB0[4] __attribute__((aligned(16)));
    s32 spA0[4] __attribute__((aligned(16)));
    f32 sp90[4] __attribute__((aligned(16)));
    f32 sp80[4] __attribute__((aligned(16)));
    f32 sp40[4][4] __attribute__((aligned(16)));

    sp80[0] = D_0047F640;
    sp80[1] = D_0047F644;
    sp80[2] = D_0047F648;
    sp80[3] = D_0047F64C;
    MtxRotY_13ce20(sp40, arg1[0]);
    MtxMulVec4_10a8c0(sp90, sp40, sp80);
    VecScale_13be00(sp90, sp90, arg1[3]);
    sceVu0AddVector(sp90, sp90, arg0);
    sp90[3] = 1.0f;
    if (CameraProjectBillboardRect_15cde0(spB0, spA0, arg1[1], arg1[1], sp90) != 0) {
        rg2d_prims(arg2, RG2D_TRISTRIP);
        rg2d_texture_node(arg2, *(s32 *)((u8 *)arg0 + 0x10));
        rg2d_uv(arg2, 0, 0);
        rg2d_rgbaq(arg2, 0x80, 0x80, 0x80, 0x30);
        rg2d_xy16(arg2, spB0[0], spB0[1], spB0[2]);
        rg2d_uv(arg2, 0x3F, 0);
        rg2d_rgbaq(arg2, 0x80, 0x80, 0x80, 0x30);
        rg2d_xy16(arg2, spA0[0], spB0[1], spB0[2]);
        rg2d_uv(arg2, 0, 0x3F);
        rg2d_rgbaq(arg2, 0x80, 0x80, 0x80, 0x30);
        rg2d_xy16(arg2, spB0[0], spA0[1], spB0[2]);
        rg2d_uv(arg2, 0x3F, 0x3F);
        rg2d_rgbaq(arg2, 0x80, 0x80, 0x80, 0x30);
        rg2d_xy16(arg2, spA0[0], spA0[1], spB0[2]);
        rg2d_flush(arg2);
    }
}
