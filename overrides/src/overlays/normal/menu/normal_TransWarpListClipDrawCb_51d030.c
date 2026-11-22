/* rg-override: replaces game/src/overlays/normal/menu/normal_TransWarpListClipDrawCb_51d030.c sha256 e51c834d8236946f84d2ca065a5256de3fa1140b8fbb6bb3f36d9ddbd2c5f058
 * why: emufinal lane ui2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_normal_TransWarpListClipDrawCb_51d030 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"
/* normal 0x0051D030 */

extern u8 D_004DB150[];

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

s32 normal_TransWarpListClipDrawCb_51d030(void *p, s32 b, s32 c, s32 d, s32 e)
{
    u8 *q;
    s32 t;
    s32 h;
    s32 w;

    q = D_004DB150;
    if (e != 0) {
        if (q != 0) {
            TextStyleSetClipRect_26f620(q, 0, 0x200, 0x127, 0x1AC);
        }
        if (p != 0) {
            rg2d_prims(p, RG2D_SPRITE);
            rg2d_scissor(RG2D_H(p), 0, 0x127, 0x200, 0x1ac);
            rg2d_flush(p);
        }
    } else {
        if (q != 0) {
            TextStyleClearClipRect_26f600((void *)(q));
        }
        t = GetDrawCtx_15de80();
        h = DrawEnvGetWidth_1451e0(t);
        w = DrawEnvGetHeight_1451d0(t);
        if (p != 0) {
            rg2d_prims(p, RG2D_SPRITE);
            rg2d_scissor(RG2D_H(p), 0, 0, h - 1, w - 1);
            rg2d_flush(p);
        }
    }
    return 1;
}
