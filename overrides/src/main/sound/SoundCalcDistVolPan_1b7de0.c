/* rg-override: replaces game/src/main/sound/SoundCalcDistVolPan_1b7de0.c sha256 9f54af26a0b2dfdf17d8ed2b01d9fbc3dd9a97b38a576088c1ec6354a5f477e4
 * why: (emufinal integration) lane kern's C2 request: sync / loop calls */
/* rgp:protos */
#define RGP_SELF_SoundCalcDistVolPan_1b7de0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_loop.h" /* rg-override: C2 kernel boundary */
#include "vec.h"

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
extern f32 D_0047D248;
extern f32 D_0047D1E0;
extern Vec4 D_00481480 __attribute__((section(".sdata")));
extern Vec4 D_00481490 __attribute__((section(".sdata")));

void SoundCalcDistVolPan_1b7de0(f32 *out0, f32 *out1, Vec4 *pos, f32 lo, f32 hi)
{ 
    Vec4 dir __attribute__((aligned(16)));
    Vec4 side __attribute__((aligned(16)));
    s32 lock;
    f32 d;
    f32 v;
    f32 f;
    f32 sq;
    s32 sign;

    lock = rg_loop_mask();
    d = VecDistance_13d3d0(pos, &D_00481480);
    v = 1.0f - (d - lo) / (hi - lo);
    if (!(d <= hi)) {
        v = 0.0f;
    }
    if (d < lo) {
        v = 1.0f;
    }
    *out0 = v;
    *out1 = 0.0f;
    *(u128 *)&dir = *(u128 *)&D_00481490;
    dir.y = 0.0f;
    VecNormalize_13bd90(&dir, &dir);
    side.y = 0.0f;
    side.x = dir.z;
    side.z = -dir.x;
    VecSub_13be40(&dir, pos, &D_00481480);
    dir.y = 0.0f;
    VecNormalize_13bd90(&dir, &dir);
    f = -Vu0InnerProduct_13bd60(&dir, &side);
    sign = 1;
    if (f < 0.0f) {
        sign = -1;
    }
    f = (f < 0.0f) ? -f : f;
    sq = f * f;
    sq = sq * sq;
    v = D_0047D248 * ((f32)sign * sq);
    *out1 = v;
    if (v < 0.0f) {
        v = -v;
    }
    *out0 *= 1.0f + D_0047D1E0 * v;
    if (lock) {
        rg_loop_unmask();
    }
}
