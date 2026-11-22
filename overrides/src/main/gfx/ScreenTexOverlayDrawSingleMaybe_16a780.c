/* rg-override: replaces game/src/main/gfx/ScreenTexOverlayDrawSingleMaybe_16a780.c sha256 17fce4b177d3d0b60ef0c4b9318ec7bb4f30fda8eb15e80df9a58af0eba2bf25
 * why: emufinal lanes api2d + fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py); the raw session (GsPktOpen .. FinalizeTags .. Commit) by hand: rg2d_raw_open / rg2d_raw_end_block / rg2d_raw_commit */
/* rgp:protos */
#define RGP_SELF_ScreenTexOverlayDrawSingleMaybe_16a780 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef struct { f32 x, y, z, w; } V4;
typedef struct { s32 a, b, c, d; } I4;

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
/*rgp*/

void ScreenTexOverlayDrawSingleMaybe_16a780(s32 arg0, V4 *arg1, s32 arg2, I4 *arg3) {
    V4 v __attribute__((aligned(16)));
    s32 t;

    v = *arg1;
    t = GetDrawCtx_15de80();
    DrawEnvGetCenterX_145130(t);
    DrawEnvGetCenterY_145120(t);
    DrawEnvGetWidth_1451e0(t);
    DrawEnvGetHeight_1451d0(t);
    DrawEnvGetHeight_1451d0(t);
    rg2d_raw_open(arg0);
    rg2d_prim_type(arg0, 6);
    rg2d_texture_node(arg0, arg2);
    rg2d_rgbaq(arg0, arg3->a, arg3->b, arg3->c, arg3->d);
    rg2d_raw_end_block(arg0);
    {
        u8 buf[8] = {0};
        ScreenTexOverlayWriteSpriteMaybe_16a890(arg0, &v, buf);
    }
    rg2d_raw_commit(arg0);
}
